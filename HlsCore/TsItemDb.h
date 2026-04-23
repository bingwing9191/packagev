#pragma once

#include <string>
#include <list>
#include <vector>
#include "CommonType.h"

class TsDbItem
{
public:
	HlsId hlsId;
	std::string filePath;
	long long startAppendOffset;
	long long endAppendOffset;
	long long startAppendDts;
	long long startAppendPts;
	long long duration;
	long long startTimestamp;
	int encode; // 0 : unknown, 1 : h264,  2 : h265

	TsDbItem() {
		encode = 0;
		startAppendOffset = endAppendOffset = startAppendDts = startAppendPts = duration = startTimestamp = 0;
	}

	bool operator<(const TsDbItem &a) const
	{
		return startTimestamp < a.startTimestamp;
	}
};

class TsItemDb
{
public:
    virtual ~TsItemDb() {};

	virtual int init(const std::string& host, int port, const std::string& account, const std::string& password, const std::string& database) = 0;

	virtual int insertItems(const std::list<TsDbItem>& items) = 0;

	virtual int getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems) = 0;

	virtual int ping() = 0;
};

