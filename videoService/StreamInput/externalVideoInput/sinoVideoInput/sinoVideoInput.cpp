#include "glog/logging.h"
#include "./sinoVideoInput.h"
#include "./libVmsStream.h"
#include "./json/json.h"
#include "../../../Common/Utility.h"
#include <fstream>
#include <stdio.h>
#include <stdlib.h>

#define FIX_SUB_STREAM_ID 1

int g_dumpCacheDeviceId = 0;

void userResourceCallback(int result, const DyVideositeGroups& dvg, const DyVideosites& dv);

void openStreamCallback(int result, const char* vid, unsigned long long streamId, void* pv);

void videoStreamCallback(const char* vid, unsigned long long streamId, const char* data, unsigned long len, void* pv);

sinoVideoInput::sinoVideoInput()
{
	_frameCb = nullptr;
	_sdkHasOpen = false;
	_frameCbUserData = nullptr;
}

sinoVideoInput::~sinoVideoInput()
{
	if (_sdkHasOpen)
	{
		close();
	}
}

int sinoVideoInput::init(externalVideoInputFrameCb frameCb, void* userData, int* psWriteFile)
{
	if (psWriteFile)
		*psWriteFile = 0;
	sinoVideoInputConfig config;
	if (loadConfig(config) != 0)
		return -1;
	if (psWriteFile)
		*psWriteFile = config.psWriteFile;

	g_dumpCacheDeviceId = config.dumpCacheDeviceId;

	int ret = VmsStreamInit(config.videoPlatformIp.c_str(), config.videoPlatformPort);
	if (ret != 0)
	{
		LOG(ERROR) << "sino sdk . VmsStreamInit failed . ret " << ret <<  "ip " << config.videoPlatformIp << " port " << config.videoPlatformPort;
		return -1;
	}
	_sdkHasOpen = true;

	ret = VmsLogin(config.videoPlatformAccount.c_str(), config.videoPlatformPassword.c_str(), userResourceCallback, this);
	if (ret != 0 && ret != 1)
	{
		LOG(ERROR) << "sino sdk . VmsLogin failed . ret " << ret << " account " << config.videoPlatformAccount << " password " << config.videoPlatformPassword; 
		VmsStreamFini();
		_sdkHasOpen = false;
		return -1;
	}

	LOG(INFO) << "sino sdk . init success platform" <<  "(" << config.videoPlatformIp << ":" << config.videoPlatformPort << ")"  
		<< " (" << config.videoPlatformAccount << ":" << config.videoPlatformPassword << ")";
	_frameCb = frameCb;
	_frameCbUserData = userData;
	return 0;
}

void sinoVideoInput::setCallback(externalVideoInputFrameCb frameCb, void* userData)
{
	_frameCb = frameCb;
	_frameCbUserData = userData;
}

long long sinoVideoInput::openStream(const std::string& deviceId, int sub, std::string& resStreamId)
{	
	resStreamId.clear(); // not in use. 

	LOG(INFO) << "sino sdk . VmsOpenStream begin . " << deviceId << ":" << sub;
	auto start = gettimeofday();
	long long ret = VmsOpenStream(deviceId.c_str(), sub, openStreamCallback, videoStreamCallback, this); 
	auto end = gettimeofday();
	LOG(INFO) << "sino sdk . VmsOpenStream end .  " << deviceId << ":" << sub << " ret " << ret << " consume " << end - start;
	if (ret <= 0)
	{
		LOG(ERROR) << "sino sdk . VmsOpenStream failed . ret " << ret << "device " << deviceId << ":" << sub;
		return -1;
	}
	else
		return ret;
}

// resStreamId is not in use.
int sinoVideoInput::closeStream(long long streamId)
{
	LOG(INFO) << "sino sdk . VmsCloseStream begin .  " <<streamId;
	auto start = gettimeofday();
	int ret = VmsCloseStream(streamId, true);
	auto end = gettimeofday();
	auto duration = end - start;
	LOG(INFO) << "sino sdk . VmsCloseStream end . " << streamId << " ret " << ret << " consume " << duration;

	if (duration > 100)
	{
		LOG(WARNING) << "sino sdk . VmsCloseStream delay . " << streamId << " ret " << ret << " consume " << duration;
	}

	return 0;	
}

 void sinoVideoInput::close()
 {
	 LOG(INFO) << "sino sdk .VmsStreamFini begin";
	 VmsStreamFini();
	 _sdkHasOpen = false;
	 LOG(INFO) << "sino sdk .VmsStreamFini end";
 }

 int sinoVideoInput::loadConfig(sinoVideoInputConfig& config)
 {
	 config.clear();

	 std::string path = getWorkPath();
	 path += OsLayer::getPathSlash();
	 path += "sinoSdkCfg.json";

	 Json::Reader reader;
	 Json::Value root;

	 std::ifstream is;
	 is.open(path.c_str(), std::ios::binary);
	 if (reader.parse(is, root, false))
	 {
		 config.videoPlatformIp = root.get("videoPlatformIp", "").asString();
		 config.videoPlatformPort = root.get("videoPlatformPort", 26020).asInt();
		 config.videoPlatformAccount = root.get("videoPlatformAccount", "").asString();
		 config.videoPlatformPassword = root.get("videoPlatformPassword", "").asString();
		 config.psWriteFile = root.get("psWriteFile", 0).asInt();
		 config.dumpCacheDeviceId = root.get("dumpCacheDeviceId", 0).asInt();

		 is.close();

		 return 0;
	 }
	 else
	 {
		 LOG(ERROR) << "json reader.parse " << path;
	 }

	 is.close();

	 return -1;
 }

 void userResourceCallback(int result, const DyVideositeGroups& dvg, const DyVideosites& dv)
 {
	 LOG(INFO) << "sino sdk . userResourceCallback . result " << result;
	 if (g_dumpCacheDeviceId > 0)
	 {
		 for (auto v : dv)
		 {
			 LOG(INFO) << "cache device " << v.VID << " " << v.Name << " " << v.GID;
		 }
	 }
 }

 void openStreamCallback(int result, const char* vid, unsigned long long streamId, void* pv)
 {
	 LOG(INFO) << "sino sdk . openStreamCallback . result " << result << " vid:" << (vid ? vid : "nullptr") << " " << streamId;
 }

 void sinoVideoInput::videoStreamCallback(const char* vid, unsigned long long streamId, const char* data, unsigned long len, void* pv)
 {
	 sinoVideoInput* videoInput = (sinoVideoInput*)pv;
	 if (videoInput)
	 {
		 if (videoInput->_frameCb)
		 {
			 if (data && len > 0)
			 {
				 int subStream = FIX_SUB_STREAM_ID; // the sino sdk doesn't provide the substream, so use the fixed 1 sub stream. 
				 videoInput->_frameCb(nullptr, vid, subStream, (const unsigned char*)data, len, videoInput->_frameCbUserData);
			 }
			 else
				 LOG(ERROR) << "sino sdk . data or len is zero . " << (vid ? vid : "nullptr") << " " << streamId;
		 }
	 }
	 else
		 LOG(ERROR) << "sino sdk . videoStreamCallback, user data's null. vid " << (vid ? vid : "nullptr") << " len " << len << " " << streamId;
 }
