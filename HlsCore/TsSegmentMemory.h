#pragma once

#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <thread> 
#include "../TsCallback.h"
#include "./TsSegmentStore.h"
#include "./OneStreamSegmentSet.h"

// TsSegmentMemory, memory ts sgements, mostly for live play . 
class TsSegmentMemory : public TsCallback, public TsSegmentStore
{
public:
	TsSegmentMemory();

	~TsSegmentMemory();

private: ///////////////////////////////// functions derived from TsCallback
	//	params	:	discountinue	-	probably the stream disconnect . must reset the decoder .
	void onNewTs(HlsId id, long long timestamp, long long startDts, long long startPts, bool forceGenerateLargeSegment, int duration, const char *data, int len);

	//				hlsType			-	don't need this param for TsSegmentMemory
	virtual int addOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id);

	virtual int delOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id);

	//////////// functions related to ts item info 
	virtual void setFilePathBase(const std::string& filePathBase) {};

	virtual int setMediaDescription(HlsId id, int tbNum, int tbDen, int fps, int videoEncode) { return 0; };

	virtual void recreateRecordFile(HlsId id, bool handleTheRemaining) {};

	virtual void setTsSegmentMaxSizeDb(int){};

private: //////////////////////////////// functions derived from TsSegmentStore
	virtual int init(const std::string& videoProcessId);

	// has reviewd . 
	//	params	:	start			-	start timestamp.
	//				end				-	end timestamp. to get the latest segments , set both start and time to be zero.
	//				internalDetail	-	no need to support. the internalDetail param is from videoHlsAdmin, it's only for history record. 	
	// return	:	0				-	succeed
	//				-1				-	error
	//				-2				-	no stream ( ts ) is available .
	virtual int getTsSegment(HlsId id, unsigned long long start, unsigned long long end, bool internalDetail, std::vector<TsItem>& tsItems, unsigned int& firstSequence);

	// encode :	0	-	unknown,	1	-	h264,	2	-	h265
	virtual int getTs(const std::string &videoAddress, std::string &data, int &encode);

private:
	static int extractUrl(const std::string& url, HlsId& id, unsigned long long& timestamp);

	static void threadTimer(TsSegmentMemory* threadParam);

private:
	std::mutex lockCommon; // suchuhui note : use read write lock instead . 
	std::set<HlsId> needStreams;
	std::map<HlsId, OneStreamSegmentSet> streamIdToSegmentSet;

	std::thread* timerThread;
	bool timerThreadAlive;
};

