#pragma once

#include <string>
#include <map>
#include <list>
#include <thread>
#include <mutex>

#include "./TsCallback.h"

class ReportTsSegmentManConfig
{
public:
	ReportTsSegmentManConfig()
	{
		clear();
	}

	void clear()
	{
		videoAdminPort = 0;
		videoAdminIp = "";
	}

	std::string videoAdminIp;
	int videoAdminPort;
};

class ReportTsSegmentManHistoryRecord
{
public:
	ReportTsSegmentManHistoryRecord()
	{
		segmentTimestampFirst = segmentTimestampNext = segmentDuration = segmentQuality = 0;
	}

	HlsId hlsId;
	int segmentTimestampFirst;
	int segmentTimestampNext;
	int segmentDuration;
	int segmentQuality;
};

class ReportTsSegmentManAliveTsSegment
{
public:
	ReportTsSegmentManAliveTsSegment()
	{
		segmentTimestampFirst = 0;
	}

	int segmentTimestampFirst;
};

class ReportTsSegmentMan : public TsCallback
{
public:
	ReportTsSegmentMan();

	~ReportTsSegmentMan();

	int init();

private:
	static int loadConfig(ReportTsSegmentManConfig &config);

	static void threadReportSegments(ReportTsSegmentMan *me);

private:
	int reportSegmentsInfoToAdmin(const std::list<ReportTsSegmentManHistoryRecord> &request);

	static void generateReportRequestJson(const std::list<ReportTsSegmentManHistoryRecord> &request, std::string *res);

private:
	// derived from TsCallback
	virtual void setFilePathBase(const std::string &filePathBase){};

	// will determine the size of each ts segment stored in database.
	virtual void setTsSegmentMaxSizeDb(int size){};

	virtual int setMediaDescription(HlsId id, int tbNum, int tbDen, int fps, int videoEncode) { return 0; };

	//	params	:	discountinue	-	probably the stream disconnect . must reset the decoder .
	virtual void onNewTs(HlsId id, long long timestamp, long long startDts, long long startPts, bool forceGenerateLargeSegment, int duration, const char *data, int len);

	virtual int addOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id);

	virtual int delOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id);

private:
	std::string _videoAdminIp;
	int _videoAdminPort;
	unsigned long long _curlHandle;

	std::thread *_threadReportSegments;
	bool _threadReportSegmentsActive;

	std::mutex _commonLock;
	std::list<ReportTsSegmentManHistoryRecord> _segmentInfoToHistoryRecord;
	std::map<HlsId, ReportTsSegmentManAliveTsSegment> _segmentInfoAliveTsSegment;
};
