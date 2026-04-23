#pragma once

#include <string>
#include <vector>
#include "CommonType.h"

class TsItem
{
public:
	TsItem() 
	{
		startTime = 0;
		startDts = 0;
		startPts = 0;
		duration = 0;
		fileSize = 0;
		forceDiscountinue = false;
	}

	// VideoId      uint64 `json:"video_file_id"` it's not necessary , can be removed .  
	std::string videoAddress;	// record address is " s=9881092&e=1076676&path=D:\VideoRecord\20190614\1048576_0_1560483211848_0.ts ",  memory address is " path=1048576_1560483211848.ts  "
	unsigned long long startTime;
	long long startDts;
	long long startPts;
	unsigned int duration;
	unsigned int fileSize; // it's not necessary, just for statistic.
	bool forceDiscountinue;
};

// TsSegmentStore
class TsSegmentStore {
public:
	virtual ~TsSegmentStore() {};

	virtual int init(const std::string& videoProcessId) = 0;

	//	params	:	start	-	start timestamp.
	//				end		-	end timestamp. to get the latest segments , set both start and time to be zero.
	// return	:	0		-	succeed
	//				-1		-	error
	//				-2		-	the stream ( ts ) is temporarily unavailable , should retry.
	virtual int getTsSegment(HlsId id, unsigned long long start, unsigned long long end, bool internalDetail, std::vector<TsItem>& tsItems, unsigned int& firstSequence) = 0;

	// memory or file , it's unknown for the outsider callers.
	// encode :	0	-	unknown,	1	-	h264,	2	-	h265
	virtual int getTs(const std::string &videoAddress, std::string &data, int &encode) = 0;
};

