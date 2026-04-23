#include "glog/logging.h"
#include "./ReportTsSegmentMan.h"
#include "./Common/Utility.h"
#include <sys/unistd.h>
#include "./Common/HttpUtility.h"
#include "./json/json.h"
#include <fstream>

ReportTsSegmentMan::ReportTsSegmentMan()
{
	_threadReportSegments = nullptr;
	_threadReportSegmentsActive = false;
	_videoAdminPort = 0;
	_curlHandle = 0;
}

ReportTsSegmentMan::~ReportTsSegmentMan()
{
	if (_threadReportSegments)
	{
		_threadReportSegmentsActive = false;
		_threadReportSegments->join();
		delete _threadReportSegments;
		_threadReportSegments = nullptr;
	}
	if (_curlHandle)
	{
		longLinkClose(_curlHandle);
		_curlHandle = 0;
	}
}

int ReportTsSegmentMan::loadConfig(ReportTsSegmentManConfig &config)
{
	config.clear();

	std::string path = getWorkPath();
	path += OsLayer::getPathSlash();
	path += "videoAdminCfg.json";

	Json::Reader reader;
	Json::Value root;

	std::ifstream is;
	is.open(path.c_str(), std::ios::binary);
	if (reader.parse(is, root, false))
	{
		config.videoAdminIp = root.get("videoAdminIp", "").asString();
		config.videoAdminPort = root.get("videoAdminPort", 0).asInt();

		is.close();

		return 0;
	}
	else
	{
		LOG(ERROR) << "json reader.parse " << path;
	}

	is.close();

	return -1;
}

int ReportTsSegmentMan::init()
{
	ReportTsSegmentManConfig config;
	if (loadConfig(config) != 0)
	{
		return -1;
	}
	if (config.videoAdminIp.empty() || config.videoAdminPort <= 0)
	{
		LOG(ERROR) << "wrong videoAdminIp or videoAdminPort " << config.videoAdminIp << " " << config.videoAdminPort;
		return -1;
	}

	_videoAdminIp = config.videoAdminIp;
	_videoAdminPort = config.videoAdminPort;
	unsigned long long curl = 0;
	if (longLinkPostCreate(&curl) != 0)
	{
		LOG(ERROR) << "longLinkPostCreate failed";
		return -1;
	}
	_curlHandle = curl;

	_threadReportSegmentsActive = true;
	_threadReportSegments = new std::thread(threadReportSegments, this);
	if (_threadReportSegments == nullptr)
	{
		return -1;
	}

	return 0;
}

void ReportTsSegmentMan::threadReportSegments(ReportTsSegmentMan *me)
{
	for (; me->_threadReportSegmentsActive;)
	{
		std::list<ReportTsSegmentManHistoryRecord> historyRecords;
		{
			std::lock_guard<std::mutex> lck(me->_commonLock);
			historyRecords.swap(me->_segmentInfoToHistoryRecord);
		}

		if (historyRecords.size() > 0)
		{
			me->reportSegmentsInfoToAdmin(historyRecords);
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(3 * 1000));
	}

	LOG(INFO) << "exit threadReportSegments";
}

void ReportTsSegmentMan::onNewTs(HlsId id, long long timestamp, long long startDts, long long startPts, bool forceGenerateLargeSegment, int duration, const char *data, int len)
{
	duration = duration / 1000; // change it to milliseconds 

	std::lock_guard<std::mutex> lck(_commonLock);

	auto found = _segmentInfoAliveTsSegment.find(id);
	if (found != _segmentInfoAliveTsSegment.end())
	{
		if (found->second.segmentTimestampFirst == 0)
			found->second.segmentTimestampFirst = timestamp / 1000;
	}
	else
	{
		LOG(WARNING) << "not found _segmentInfoAliveTsSegment " << id << " " << timestamp << " " << duration;
		return;
	}

	if (_segmentInfoToHistoryRecord.size() < 30 * 1000)
	{
		ReportTsSegmentManHistoryRecord one;
		one.hlsId = id;
		one.segmentTimestampFirst = found->second.segmentTimestampFirst;
		one.segmentTimestampNext = timestamp / 1000;
		one.segmentDuration = duration;

		_segmentInfoToHistoryRecord.push_back(one);
	}
	else
	{
		LOG(ERROR) << "_segmentInfoToHistoryRecord too many . drop one " << _segmentInfoToHistoryRecord.size() << " " << id << " " << timestamp << " " << duration;
	}
}

int ReportTsSegmentMan::addOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id)
{
	if (hlsType == PROTOCOL_HLS_TYPE_RECORD)
	{
		std::lock_guard<std::mutex> lck(_commonLock);

		ReportTsSegmentManAliveTsSegment one;
		_segmentInfoAliveTsSegment[id] = one;
	}
	return 0;
}

int ReportTsSegmentMan::delOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id)
{
	std::lock_guard<std::mutex> lck(_commonLock);

	auto found = _segmentInfoAliveTsSegment.find(id);
	if (found != _segmentInfoAliveTsSegment.end())
	{
		_segmentInfoAliveTsSegment.erase(found);
	}
	else
	{
		LOG(WARNING) << "not found " << id;
	}

	return 0;
}

void ReportTsSegmentMan::generateReportRequestJson(const std::list<ReportTsSegmentManHistoryRecord> &request, std::string *res)
{
	std::string &str = *res;
	str.clear();

	str += "{";
	str += "\"segments\":";
	str += "[";

	int count = 0;
	for (auto v : request)
	{
		char num[32];

		std::string one;
		one += "{";
		one += "\"id\"";
		one += ":";

		one += "\"";
		one += v.hlsId;
		one += "\"";
		one += ",";

		one += "\"tsTimeF\"";
		one += ":";
		sprintf(num, "%d", v.segmentTimestampFirst);
		one += num;
		one += ",";

		one += "\"tsTimeN\"";
		one += ":";
		sprintf(num, "%d", v.segmentTimestampNext);
		one += num;
		one += ",";

		one += "\"tsDur\"";
		one += ":";
		sprintf(num, "%d", v.segmentDuration);
		one += num;
		one += ",";

		one += "\"tsQau\"";
		one += ":";
		sprintf(num, "%d", v.segmentQuality);
		one += num;

		one += "}";

		if (count > 0)
		{
			str += ",";
		}

		str += one;
		++count;
	}

	str += "]";
	str += "}";
}

int ReportTsSegmentMan::reportSegmentsInfoToAdmin(const std::list<ReportTsSegmentManHistoryRecord> &request)
{
	std::string url("http://");
	url += _videoAdminIp;

	char num[32];
	sprintf(num, ":%d", _videoAdminPort);
	url += num;

	url += "/videoRecord";
	url += "/reportTsSegments";
	std::string contentType = "Content-Type: application/json";

	std::string reqJson;
	generateReportRequestJson(request, &reqJson);
	std::string resJson;
	if (longLinkHttpPost(_curlHandle, url, contentType, reqJson, resJson) == 0)
	{
	}
	else
	{
		LOG(ERROR) << "httpPost failed " << url << " " << reqJson.size();
	}

	return -1;
}
