#pragma once

#include <string>
#include <list>
#include <mutex>
#include <vector>
#include <thread>

#include "./TsItemDb.h"

class TsItemInfo;

class OneTsThreadParam {
public:
	std::thread* thread;
	TsItemDb* itemDb;
	std::list<TsDbItem> lsItems;
};

// ts item info
class TsItemInfo
{
public:
	TsItemInfo();
	
	~TsItemInfo();

	int init(HlsId hlsId, int videoEncode);

	void setNewFilePath(const std::string& path);	

	void commitTs(long long startAppendOffset, long long endAppendOffset, long long startTimestamp, long long startDts, long long startPts, int duration);

	static TsItemDb* getTsItemDb();
	
private:
	void resetTsState();

	static int initStaticDbAndThread();

	static void threadTsDuration(OneTsThreadParam* threadParam);

private:
	long long dtsDurationToMsDuration(long long dts);

private:
	std::string filePath;

	HlsId hlsId;
	int videoEncode; // 0 - unknown,  1 - h264, 2  - h265

private:	
	static OneTsThreadParam* threadParam;
	static std::mutex lockThreadParam;    // lock only for threadParam
};

