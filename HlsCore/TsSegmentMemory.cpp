#include "glog/logging.h" 
#include "./TsSegmentMemory.h"
#include "../Common/Utility.h"
#include <iostream>
#include <chrono>
#include <thread>

const char* VIDEO_URI_SEP	= "_";

// has reviewed . 
TsSegmentMemory::TsSegmentMemory()
{
	timerThread = nullptr;
	timerThreadAlive = false;
}

TsSegmentMemory::~TsSegmentMemory()
{
	if (timerThread != nullptr)
	{
		timerThreadAlive = false;
		timerThread->join();
		delete timerThread;
		timerThread = nullptr;
	}
}

int TsSegmentMemory::init(const std::string& videoProcessId)
{
	timerThreadAlive = true;
	timerThread = new std::thread(&TsSegmentMemory::threadTimer, this);
	if (timerThread != nullptr)
	{		
		return 0;
	}
	else
	{
		timerThreadAlive = false;
		return -1;
	}
}

/*
										now(present time)
												 |
												 |
												 |
												 \/
//////////////////////////////////////////////////
########--------------------**********************
########--------------------**********************
########--------------------**********************
//////////////////////////////////////////////////
		/\					/\					/\
		|					|					|
		|					|					|
		|					|					|
		|					---------------------
	ts expire time		available ts segments for m3u8 download . 
(ts removed from memory)
*/

// reviewed .
//	params	:	discountinue	-	probably the stream disconnect . must reset the decoder .
void TsSegmentMemory::onNewTs(HlsId id, long long timestamp, long long startDts, long long startPts, bool forceGenerateLargeSegment, int duration, const char *data, int len)
{
	if (data == nullptr || len == 0) 
		return; // return if the data is empty even though if forceGenerateLargeSegment is true ( the forceGenerateLargeSegment can be ignored when the data is empty)

	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = needStreams.find(id);
	if (found == needStreams.end())
	{
		return;
	}
	
	auto foundSegmentSet = streamIdToSegmentSet.find(id);
	if (foundSegmentSet == streamIdToSegmentSet.end())
	{
		OneStreamSegmentSet one;
		streamIdToSegmentSet[id] = one;
		LOG(INFO) << "created OneStreamSegmentSet " << id;
		foundSegmentSet = streamIdToSegmentSet.find(id);
	}

	OneStreamSegmentSet* segmentSet = &foundSegmentSet->second;
	segmentSet->addOneSegment(timestamp, startDts, forceGenerateLargeSegment, duration, data, len);
	LOG(INFO) << "add one segment " << "streamId " << id << " " << " timestamp " << timestamp << " startDts " << startDts << " duration " << duration << " discountinue " << forceGenerateLargeSegment << " len " << len;
}

// reviewed .
int TsSegmentMemory::addOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id)
{
	LOG(INFO) << "TsSegmentMemory::addOneInput " << id;

	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = needStreams.find(id);
	if (found != needStreams.end())
	{
		LOG(WARNING) << "TsSegmentMemory::addOneInput already existing " << id;
		return 1;
	}

	needStreams.insert(id);
	return 0;
}

// reviewed .
int TsSegmentMemory::delOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id)
{
	LOG(INFO) << "TsSegmentMemory::delOneInput " << id;

	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = needStreams.find(id);
	if (found != needStreams.end())
	{
		needStreams.erase(found);
		return 0;
	}
	else
	{
		LOG(INFO) << " needStreams not found " << id;
		return -1;
	}
}

// has reviewd . 
//	params	:	start			-	start timestamp.
//				end				-	end timestamp. to get the latest segments , set both start and time to be zero.
//				internalDetail	-	no need to support. the internalDetail param is from videoHlsAdmin, it's only for history record. 	
// return	:	0				-	succeed
//				-1				-	error
//				-2				-	no stream ( ts ) is available .
int TsSegmentMemory::getTsSegment(HlsId id, unsigned long long start, unsigned long long end, bool internalDetail, std::vector<TsItem>& tsItems, unsigned int& firstSequence)
{
	tsItems.clear();

	if (id.empty())
	{
		LOG(ERROR) << "zero stream id ";
		return -1;
	}

	std::lock_guard<std::mutex> lck(lockCommon);

	auto foundSegmentSet = streamIdToSegmentSet.find(id);
	if (foundSegmentSet == streamIdToSegmentSet.end())
	{
		LOG(WARNING) << "not found stream " << id << " " << start << " " << end;
		return -2;
	}
	
	std::vector<TsSegmentItem> tsSegments;
	if (start == 0 && end == 0)
	{
		foundSegmentSet->second.getLastNewTsSegments(1000, tsSegments, true);
	}
	else
	{
		foundSegmentSet->second.getTsSegment(start, end, tsSegments, true); // for live hls, it's not needed currently . 
	}

	int i = 0;
	for (auto& v : tsSegments)
	{
		char address[64];
		sprintf(address, "%s%s%lld.ts", id.c_str(), VIDEO_URI_SEP, v.timestamp);

		TsItem tsItem;
		tsItem.duration = v.duration;
		tsItem.fileSize = v.length;
		tsItem.forceDiscountinue = v.forceDiscoutinue;
		tsItem.startDts = v.startDts;
		tsItem.startTime = v.timestamp;
		tsItem.videoAddress = "path=";
		tsItem.videoAddress += address;

		tsItems.push_back(tsItem);
		// TsItem* add = &(tsItems[i]);		
		// add->videoAddress.swap(v.tsSegment); why added this code ? comment it . 

		if (i == 0)
			firstSequence = v.sequence;
		++i;		
	}

	if (tsItems.empty())
	{
		return -2;
	}

	return 0;	
}

// reviewed .
int TsSegmentMemory::getTs(const std::string &url, std::string &data, int &encode)
{
	data.clear();
	encode = 0;

	std::vector<std::string> vec;
	if (seperateString(url, "=", vec) != 2)
	{
		LOG(ERROR) << "invalid path " << url;
		return -1;
	}	

	HlsId id;
	unsigned long long timestamp = 0;
	if (extractUrl(vec[1], id, timestamp) != 0)
	{
		LOG(WARNING) << "illegal video url " << url;
		return -1;
	}

	std::lock_guard<std::mutex> lck(lockCommon);

	auto foundSegmentSet = streamIdToSegmentSet.find(id);
	if (foundSegmentSet == streamIdToSegmentSet.end())
	{
		LOG(WARNING) << "not found stream " << id << " " << timestamp;
		return -1;
	}

	int res = foundSegmentSet->second.getOneSegment(timestamp, data);
	if (res != 0)
	{
		LOG(WARNING) << "not found timestamp " << id << " " << timestamp;
		return -1;
	}

	LOG(INFO) << "TsSegmentMemory::getTs res . streamId " << id << " timestamp " << timestamp << " ts len " << data.size();

	return 0;
}

// reviewed . 
int TsSegmentMemory::extractUrl(const std::string& url, HlsId& id, unsigned long long& timestamp)
{
	id.clear();
	timestamp = 0;

	auto found = url.find(VIDEO_URI_SEP);
	if (found == std::string::npos)
	{
		return -1;
	}

	std::string one;
	one.assign(url.c_str(), found);
	id =one;

	one = url.c_str() + found + 1;
	timestamp = strtoull(one.c_str(), nullptr, 10);

	return 0;
}

// reviewed . 
void TsSegmentMemory::threadTimer(TsSegmentMemory* threadParam)
{
	long long lastProcess = gettimeofday();
	for (;threadParam->timerThreadAlive;)
	{
		auto now = gettimeofday();
		if (now - lastProcess >= 5000)
		{
			lastProcess = now;
			std::lock_guard<std::mutex> lck(threadParam->lockCommon);

			for (auto v = threadParam->streamIdToSegmentSet.begin(); v != threadParam->streamIdToSegmentSet.end();)
			{
				if (v->second.rollOutSegment() == 0)
				{
					auto former = v;
					++v;
					threadParam->streamIdToSegmentSet.erase(former);
				}
				else
				{
					++v;
				}
			}
		}		
		std::this_thread::sleep_for(std::chrono::seconds(1)); // sleep for 1 second for exiting thread quickly . 
	}
	
	LOG(INFO) << "exit TsSegmentMemory::timerThread";
}
