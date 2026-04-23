#include "glog/logging.h"
#include "./HlsCenterClient.h"
#include "./Common/HttpUtility.h"
#include "./json/json.h"

HlsCenterClient::HlsCenterClient()
{
	_videoCenterPort = 0;
	_curlHandle = 0;
}

HlsCenterClient::~HlsCenterClient()
{
	if (_curlHandle)
	{
		longLinkClose(_curlHandle);
		_curlHandle = 0;
	}
}

int HlsCenterClient::init(const std::string &videoCenterIp, int videoCenterPort)
{
	if (videoCenterIp.size() > 0 && videoCenterPort > 0)
	{
		if (httpInit() != 0)
		{
			LOG(ERROR) << "httpInit failed";
			return -1;
		}
		LOG(INFO) << " video Center config " << videoCenterIp << ":" << videoCenterPort;

		_videoCenterIp = videoCenterIp;
		_videoCenterPort = videoCenterPort;

		unsigned long long curl = 0;
		if (longLinkPostCreate(&curl) != 0)
		{
			LOG(ERROR) << "longLinkPostCreate failed";
			return -1;
		}
		_curlHandle = curl;

		return 0;
	}
	else
		return -1;
}

void generateReportRequestJson(const std::string &videoMediaId, const std::map<std::string, HlsCenterClientTasksState> &request, std::string *res)
{
	/*
	{
   "HlsVideoId":"18f78ae87907fab0",
	"Tasks":[{"Id":"4000071111000000","State":2}, {"Id":"40000722222000000","State":1}]
}
	*/
	std::string &str = *res;
	str.clear();

	str += "{";
	str += "\"hlsVideoId\":";
	str += "\"";
	str += videoMediaId;
	str += "\"";
	str += ",";

	str += "\"tasks\":";
	str += "[";

	int count = 0;
	for (auto v : request)
	{
		std::string one;
		one += "{";
		one += "\"id\"";
		one += ":";

		one += "\"";
		one += v.second.taskId;
		one += "\"";

		one += ",";

		one += "\"state\"";
		one += ":";
		char num[32];
		sprintf(num, "%d", v.second.taskState);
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

int paraseReportResponseJson(const std::string &json, std::map<std::string, HlsCenterClientTasksNew> *res)
{
	/*
	{
		"Tasks":[{"Id":"4000071111000000","Url":"sino:4000071111000000"}, {"Id":"40000722222000000","Url":"sino:40000722222000000"}]
	}
	*/

	res->clear();

	Json::Reader reader;
	Json::Value root;

	if (reader.parse(json, root, false))
	{
		auto tasks = root["tasks"];
		int sz = tasks.size();

		for (int i = 0; i < sz; ++i)
		{
			auto &one = tasks[i];
			auto id = one.get("id", "").asString();
			auto url = one.get("url", "").asString();

			HlsCenterClientTasksNew oneTask;
			oneTask.taskId = id;
			oneTask.taskUrl = url;
			(*res)[id] = oneTask;
		}

		return 0;
	}
	else
	{
		LOG(ERROR) << "paraseReportResponseJson reader.parse failed " << json;
		return -1;
	}
}

std::string HlsCenterClient::getHttpHostUrl()
{
	std::string ret("http://");
	ret += _videoCenterIp;

	char num[32];
	sprintf(num, ":%d", _videoCenterPort);
	ret += num;

	return ret;
}

int HlsCenterClient::reportTasks(const std::string &videoMediaId, const std::map<std::string, HlsCenterClientTasksState> &request, std::map<std::string, HlsCenterClientTasksNew> *response)
{
	response->clear();
	if (videoMediaId.empty())
	{
		LOG(ERROR) << "videoMediaId's zero";
		return -1;
	}

	auto url = getHttpHostUrl();
	url += "/videoCenter";
	url += "/reportTasks";
	std::string contentType = "Content-Type: application/json";

	std::string reqJson;
	generateReportRequestJson(videoMediaId, request, &reqJson);
	std::string resJson;
	if (longLinkHttpPost(_curlHandle, url, contentType, reqJson, resJson) == 0)
	{
		if (paraseReportResponseJson(resJson, response) == 0)
			return 0;
	}
	else
	{
		LOG(ERROR) << "httpPost failed " << url << " " << reqJson.size();
	}

	return -1;
}
