#ifndef EXTERNAL_VIDEO_INPUT_MAN_H
#define EXTERNAL_VIDEO_INPUT_MAN_H

#include "./externalVideoInput/externalVideoInput.h"
#include "./externalVideoInput/sinoVideoInput/sinoVideoInput.h"
#include "./externalVideoInput/sinoVideoInput/fileVideoInput.h"
#include "PsHeaderLocate.h"

#include <mutex>
#include <map>

class externalVideoInputManItem
{
public:
	externalVideoInputManItem()
	{
		offset = 0;
		file = nullptr;
		hasPsHeader = 0;
		totalFrameLen = 0;
		sinoStreamId = 0;
	}

	size_t offset;
	std::string data;
	long long totalFrameLen; // just to statistic the total frame length.
	FILE* file;
	int hasPsHeader;
	PsHeaderLocate psHeaderLocate;
	long long sinoStreamId;
};

class externalVideoInputMan
{
public:
	externalVideoInputMan();

	~externalVideoInputMan();

	int init();

	int openStream(const std::string &deviceId, int sub);

	int closeStream(const std::string &deviceId, int sub);

	int takeFrame(const std::string &deviceId, int len, std::string *frame);

	int getTotalFrameLen(const std::string &deviceId, long long *len);

	int clearFrame(const std::string &deviceId);

	int isStreamOpen(const std::string &deviceId, int sub);

private:
	externalVideoInput* _externalVideoInput;
	std::mutex _commonLock;
	std::map<std::string, externalVideoInputManItem> _devicesFrame;
	int _psWriteFile;

private:
	static void frameCallback(const char* streamId, const char* deviceId, int subStream, const unsigned char* data, int len, void* userData);

};

#endif
