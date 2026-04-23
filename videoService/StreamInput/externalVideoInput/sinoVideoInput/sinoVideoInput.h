#ifndef SINO_VIDEO_INPUT_H
#define SINO_VIDEO_INPUT_H

#include <string>
#include "../externalVideoInput.h"

class sinoVideoInputConfig
{
public:
	sinoVideoInputConfig()
	{
		clear();
	}

	void clear()
	{
		videoPlatformIp.clear();
		videoPlatformAccount.clear();
		videoPlatformPassword.clear();
		videoPlatformPort = 0;
		psWriteFile = 0;
		dumpCacheDeviceId = 0;
	}

	std::string videoPlatformIp;
	int videoPlatformPort;
	std::string videoPlatformAccount;
	std::string videoPlatformPassword;
	int psWriteFile;
	int dumpCacheDeviceId;
};

class sinoVideoInput : public externalVideoInput
{
public:
	sinoVideoInput();

	~sinoVideoInput();

	virtual int init(externalVideoInputFrameCb frameCb, void* userData, int* psWriteFile);

	virtual void setCallback(externalVideoInputFrameCb frameCb, void* userData);

	virtual long long openStream(const std::string& deviceId, int sub, std::string& resStreamId);

	// resStreamId is not in use.
	virtual int closeStream(long long streamId);

	virtual void close();

private:
	static int loadConfig(sinoVideoInputConfig& config);

	static void videoStreamCallback(const char* vid, unsigned long long streamId, const char* data, unsigned long len, void* pv);

private:
	externalVideoInputFrameCb _frameCb;
	void* _frameCbUserData;
	bool _sdkHasOpen;
};

#endif