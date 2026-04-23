#ifndef FILE_VIDEO_INPUT_H
#define FILE_VIDEO_INPUT_H

#include <string>
#include "../externalVideoInput.h"
#include <thread>
#include <unordered_map>
#include <mutex>

struct FviStreamInfo {
	std::string deviceId_;
    std::thread* thread_;
    bool active_;
	externalVideoInputFrameCb frameCb_;
	void* frameCbUser_;
};

// just for test. the exact video record system doesn't need this class . 
class fileVideoInput : public externalVideoInput
{
public:
	fileVideoInput();

	~fileVideoInput();

	virtual int init(externalVideoInputFrameCb frameCb, void* userData, int* psWriteFile);

	virtual void setCallback(externalVideoInputFrameCb frameCb, void* userData);

	virtual long long openStream(const std::string& deviceId, int sub, std::string& resStreamId);

	// resStreamId is not in use.
	virtual int closeStream(long long streamId);

	virtual void close();

private:
	static void readFileAndCallback(FviStreamInfo* info);

private:
	externalVideoInputFrameCb frameCb_;
    void* userData_ ;
    std::unordered_map<std::string, FviStreamInfo*> streams_;
    std::mutex mutex_;
    std::mutex streamMutex_;

};

#endif