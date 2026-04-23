#pragma once

#include <string>
#include "../TsCallback.h"
#include "CommonType.h"

// TsSegmentDurationMedia
class TsSegmentDurationMedia
{
public:
	virtual ~TsSegmentDurationMedia(){};

	virtual int initOnce(const std::string& videoProcessId) = 0;

	virtual	void closeOne() = 0;

	virtual int init(HlsId id, const std::string& base) = 0;

	// for writting :
	//	return	:	0		-	success
	//				-1		-	the file has recreated
	//				-2		-	the file has recreated, should handle the remaining data . 
	//				-10		-	system error .
	virtual int appendTsSegment(long long timestamp, int duration, const char *data, int len, std::string &newFilePath, long long &fileStartOffset, long long &fileEndOffset) = 0;

	// for reading :
	virtual int readFile(const std::string& path, unsigned long long offset, unsigned long long size, std::string& data) = 0;

	// keep alive the task, when the current process is cored, other process will hand over the task and complete it. only for aws store, file store has no need to implement this function.
	virtual void keepAlivePreventProcessReboot() = 0;
};

