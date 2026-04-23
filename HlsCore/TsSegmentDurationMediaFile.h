#pragma once

#include "./TsSegmentDurationMedia.h"

// TsSegmentDurationMediaFile
class TsSegmentDurationMediaFile : public TsSegmentDurationMedia
{
public:
	TsSegmentDurationMediaFile();

	~TsSegmentDurationMediaFile();

private: // all function reherited from TsSegmentDurationMedia
	int initOnce(const std::string& videoProcessId){return 0;};

	void closeOne(){};

	int init(HlsId id, const std::string& base);

	// for writting :
	//	return	:	0		-	success
	//				-1		-	the file has recreated
	//				-2		-	the file has recreated, should handle the remaining data .
	//				-10		-	system error .
	int appendTsSegment(long long timestamp, int duration, const char *data, int len, std::string &newFilePath, long long &fileStartOffset, long long &fileEndOffset);

	// for reading :
	int readFile(const std::string& path, unsigned long long offset, unsigned long long size, std::string& data);

	// keep alive the task, when the current process is cored, other process will hand over the task and complete it. only for aws store, file store has no need to implement this function.
	void keepAlivePreventProcessReboot(){};

private:
	int recreateRecordFile(bool handleTheRemaining, std::string* resNewPath);

	void relaseResource(bool handleTheRemaining);

	static int createRecordDayDir(const std::string filePathBase, std::string &newPath);

	static int createRecordHlsIdBucketDir(const std::string filePathBase, const std::string hlsId, std::string &newPath);

	int appendToFile(const char* data, int len);

private:
	HlsId hlsId;
	FILE *fileAppend;
	std::string filePathBase;
	long long fileAppendFileSize;
	std::string filePathDebug;

};

