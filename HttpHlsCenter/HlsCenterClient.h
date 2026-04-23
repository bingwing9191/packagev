#pragma once

#include <string>
#include <vector>
#include <map>

class HlsCenterClientTasksState
{
public:
	HlsCenterClientTasksState()
	{
		taskState = 0;
		param = 0;
	}

	std::string taskId;
	int taskState;
	unsigned long long param;
};

class HlsCenterClientTasksNew
{
public:
	std::string taskId;
	std::string taskUrl;
};

class HlsCenterClient
{
public:
	HlsCenterClient();

	~HlsCenterClient();

	int init(const std::string &videoCenterIp, int videoCenterPort);

	int reportTasks(const std::string &videoMediaId, const std::map<std::string, HlsCenterClientTasksState> &request, std::map<std::string, HlsCenterClientTasksNew> *response);

private:
	std::string getHttpHostUrl();

private:
	std::string _videoCenterIp;
	int _videoCenterPort;
	unsigned long long _curlHandle;
};
