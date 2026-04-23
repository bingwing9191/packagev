#pragma once

#include "./HlsCore/HlsProtocolDataMan.h"
#include "CommonType.h"
#include <string>
#include <map>
#include <thread>
#include "./HttpHlsCenter/HlsCenterClient.h"

#include "./videoService/VideoProcessService.h"
#include "./HlsCore/HlsProtocolDataMan.h"

class DispatcherManConfig
{
public:
	DispatcherManConfig()
	{
		clear();
	}

	void clear()
	{
		videoCenterPort = 0;
		videoCenterIp = "";
	}

	std::string videoCenterIp;
	int videoCenterPort;
};

class DispatcherMan
{
public:
	DispatcherMan();

	~DispatcherMan();

	std::string initVideoProcessId();

	int init(VideoProcessService *videoProcess, HlsProtocolDataMan *hlsProtocolDataMan);

private:
	static int loadConfig(DispatcherManConfig &config);

	static void threadSyncTasks(DispatcherMan *me);

private:
	int syncCenterTasks(const std::map<std::string, HlsCenterClientTasksState> &localTasks,
						std::vector<HlsCenterClientTasksNew> &addTasks, std::vector<HlsCenterClientTasksState> &delTasks);

	void updateTaskState(std::map<std::string, HlsCenterClientTasksState> &tasks);

	int addOneStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string &url, unsigned long long *resStreamId);

private:
	unsigned long long getNextStreamId();

	void increateNextStreamId();

	static SERVICE_INPUT_TYPE guessInputType(const std::string &url);

private:
	void debug();

	static std::string getVideoProcessId();

private:
	VideoProcessService *_videoProcess;
	HlsProtocolDataMan *_hlsProtocolDataMan;
	std::thread *_threadSyncTasks;
	bool _threadSyncTasksActive;

	std::string _videoProcessId;
	HlsCenterClient _hlsCenterClient;
	unsigned long long _nextStreamId;
};
