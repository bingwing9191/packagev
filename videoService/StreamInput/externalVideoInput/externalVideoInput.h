#ifndef EXTERNAL_VIDEO_INPUT_H
#define EXTERNAL_VIDEO_INPUT_H

#include <string>

// currently streamId is not in use.
typedef void(*externalVideoInputFrameCb)(const char* streamId, const char* deviceId, int subStream, const unsigned char* data, int len, void* userData);

class externalVideoInput 
{
public:
	virtual ~externalVideoInput() {};

	virtual int init(externalVideoInputFrameCb frameCb, void* userData, int* psWriteFile) = 0;

	virtual void setCallback(externalVideoInputFrameCb frameCb, void* userData) = 0;

	virtual long long openStream(const std::string& deviceId, int sub, std::string& resStreamId) = 0;

	virtual int closeStream(long long streamId) = 0;

	virtual void close() = 0;
};

#endif