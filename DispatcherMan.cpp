#include "glog/logging.h"
#include "./DispatcherMan.h"
#include "./Common/Utility.h"
#include <sys/unistd.h>
#include <sys/syscall.h>
#include "./json/json.h"
#include <fstream>
#include <sys/sysinfo.h>
#include <sys/time.h>

#define gettid() syscall(__NR_gettid)

DispatcherMan::DispatcherMan()
{
	_videoProcess = nullptr;
	_hlsProtocolDataMan = nullptr;
	_nextStreamId = 100;
	_threadSyncTasks = nullptr;
	_threadSyncTasksActive = false;
}

DispatcherMan::~DispatcherMan()
{
	if (_threadSyncTasks)
	{
		_threadSyncTasksActive = false;
		_threadSyncTasks->join();
		delete _threadSyncTasks;
		_threadSyncTasks = nullptr;
	}
}

std::string DispatcherMan::getVideoProcessId()
{
	struct timeval tv;
	::gettimeofday(&tv, 0);

	unsigned long long now = (static_cast<unsigned long long>(tv.tv_sec) << 32) | tv.tv_usec;
	unsigned int pid = getpid();
	unsigned int tid = gettid(); // should add the cpu-id to compute. the __get_cpuid with the include of <cpuid.h> can do it, but no clue whether it's safe.

	struct sysinfo info;
	sysinfo(&info);
	unsigned int mem = (unsigned int)(info.freeram * info.mem_unit);

	char ret[64];
	sprintf(ret, "%016llx_%08x_%08x_%08x", now, pid, tid, mem);

	return ret;
}

int DispatcherMan::loadConfig(DispatcherManConfig &config)
{
	config.clear();

	std::string path = getWorkPath();
	path += OsLayer::getPathSlash();
	path += "videoCenterCfg.json";

	Json::Reader reader;
	Json::Value root;

	std::ifstream is;
	is.open(path.c_str(), std::ios::binary);
	if (reader.parse(is, root, false))
	{
		config.videoCenterIp = root.get("videoCenterIp", "").asString();
		config.videoCenterPort = root.get("videoCenterPort", 0).asInt();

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

std::string DispatcherMan::initVideoProcessId()
{
	_videoProcessId = getVideoProcessId();
	return _videoProcessId;
}

int DispatcherMan::init(VideoProcessService *videoProcess, HlsProtocolDataMan *hlsProtocolDataMan)
{
	_videoProcess = videoProcess;
	_hlsProtocolDataMan = hlsProtocolDataMan;

	DispatcherManConfig config;
	if (loadConfig(config) != 0)
	{
		return -1;
	}
	if (config.videoCenterIp.empty() || config.videoCenterPort <= 0)
	{
		LOG(ERROR) << "wrong videoCenterIp or videoCenterPort " << config.videoCenterIp << " " << config.videoCenterPort;
		return -1;
	}

	if (_videoProcessId.empty())
		_videoProcessId = getVideoProcessId();
	LOG(INFO) << "videoProcessId " << _videoProcessId;

	if (_hlsCenterClient.init(config.videoCenterIp, config.videoCenterPort) != 0)
	{
		LOG(ERROR) << "hlsCenterClient.init failed " << config.videoCenterIp << " " << config.videoCenterPort;
		return -1;
	}

	_threadSyncTasksActive = true;
	_threadSyncTasks = new std::thread(threadSyncTasks, this);
	if (_threadSyncTasks == nullptr)
	{
		return -1;
	}

	return 0;
}

void tasksToString(const std::map<std::string, HlsCenterClientTasksState> &tasks, std::string &data)
{
	data.clear();
	int total = 0;
	for (auto v : tasks)
	{
		if (++total > 20)
		{
			data += "......";
			break;
		}
		data += "taskId ";
		data += v.second.taskId;

		char num[32];
		sprintf(num, "state %d / ", (int)v.second.taskState);
		data += num;
	}
}

void tasksToString(const std::map<std::string, HlsCenterClientTasksNew> &tasks, std::string &data)
{
	data.clear();
	int total = 0;
	for (auto v : tasks)
	{
		if (++total > 20)
		{
			data += "......";
			break;
		}
		data += "taskId ";
		data += v.second.taskId;
		data += " ";

		data += "url ";
		data += v.second.taskUrl;
		data += " / ";
	}
}

int DispatcherMan::syncCenterTasks(const std::map<std::string, HlsCenterClientTasksState> &localTasks,
								   std::vector<HlsCenterClientTasksNew> &addTasks, std::vector<HlsCenterClientTasksState> &delTasks)
{
	addTasks.clear();
	delTasks.clear();

	std::string taskInfo;
	tasksToString(localTasks, taskInfo);
	LOG(INFO) << "sendNeedTask vpId " << _videoProcessId << " taskInfo : " << taskInfo;

	std::map<std::string, HlsCenterClientTasksNew> res;
	if (_hlsCenterClient.reportTasks(_videoProcessId, localTasks, &res) != 0)
	{
		LOG(ERROR) << "hlsCenterClient.reportTasks failed ";
		return -1;
	}

	tasksToString(res, taskInfo);
	LOG(INFO) << "sendNeedTask return " << taskInfo;

	for (auto v : res)
	{
		auto found = localTasks.find(v.first);
		if (found == localTasks.end())
		{
			addTasks.push_back(v.second);
		}
	}

	for (auto v : localTasks)
	{
		auto found = res.find(v.first);
		if (found == res.end())
		{
			delTasks.push_back(v.second);
		}
	}

	return 0;
}

void DispatcherMan::updateTaskState(std::map<std::string, HlsCenterClientTasksState> &tasks)
{
	std::vector<unsigned long long> ids;
	std::map<unsigned long long, enum VpStreamState> state;

	for (auto &v : tasks)
	{
		ids.push_back(v.second.param);
	}
	_videoProcess->getOutputStreamState(ids, state); // getOutputStreamState is more accurate, but it's in block mode, use getStreamState instead.

	for (auto i = tasks.begin(); i != tasks.end(); ++i)
	{
		auto found = state.find(i->second.param);
		if (found != state.end())
		{
			i->second.taskState = found->second;
		}
		else
			i->second.taskState = VpStreamStateOffline;
	}
}

void DispatcherMan::threadSyncTasks(DispatcherMan *me)
{
	std::map<std::string, HlsCenterClientTasksState> localTasks;
	for (; me->_threadSyncTasksActive;)
	{
		me->updateTaskState(localTasks);

		std::vector<HlsCenterClientTasksNew> addTasks;
		std::vector<HlsCenterClientTasksState> delTasks;

		if (me->syncCenterTasks(localTasks, addTasks, delTasks) == 0)
		{
			for (auto v : delTasks)
			{
				LOG(INFO) << "shutdown the former task " << v.taskId << " streamId " << v.param;
				me->_videoProcess->delOneInput(v.param);
				me->_hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, v.taskId); // must modify, TsSegmentDurationMediaAws::~TsSegmentDurationMediaAws() is in block mode.
				localTasks.erase(v.taskId);
			}

			for (auto v : addTasks)
			{
				LOG(INFO) << "start an new task "
						  << "taskId " << v.taskId << " url " << v.taskUrl;

				unsigned long long streamId = 0;
				if (me->addOneStream(PROTOCOL_HLS_TYPE_RECORD, v.taskId, v.taskUrl, &streamId) == 0)
				{
					HlsCenterClientTasksState one;
					one.taskId = v.taskId;
					one.taskState = VpStreamStateNone;
					one.param = streamId;

					localTasks[one.taskId] = one;
				}
			}
		}
		else
		{
			LOG(ERROR) << "syncCenterTasks failed";
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(900));
	}
}

int DispatcherMan::addOneStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string &url, unsigned long long *resStreamId)
{
	*resStreamId = 0;

	SERVICE_INPUT_TYPE inputType = guessInputType(url);
	if (inputType == SERVICE_INPUT_TYPE_UNKNOWN)
	{
		LOG(WARNING) << "unsupported input type " << url;
		return -1;
	}

	LOG(INFO) << "try creating a new stream hlsId . " << hlsId << " url " << url;
	std::set<SERVICE_TASK_TYPE> tasksType;
	tasksType.insert(SERVICE_TASK_TYPE_STORE);

	ParamConfig noneConfig;
	ParamConfig vsdkConfig;
	PX_VSDK_PARAM vsdkParam[1];
	strcpy(vsdkParam[0].key, PARAM_CONFIG_KEY_HLS_ID);
	if (hlsId.size() >= sizeof(vsdkParam[0].value))
	{
		LOG(ERROR) << "too long the hls id " << hlsId;
		return -1;
	}
	strcpy(vsdkParam[0].value, hlsId.c_str());
	vsdkConfig.initByParamsVector(vsdkParam, sizeof(vsdkParam) / sizeof(vsdkParam[0]));

	auto streamId = getNextStreamId();
	if (_videoProcess->addOneInput(streamId, streamId, url, inputType, noneConfig, vsdkConfig, tasksType) != 0)
	{
		LOG(ERROR) << "_videoProcess->addOneInput failed streamId " << hlsId << " url " << url;
		_hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, hlsId);
		return -1;
	}
	increateNextStreamId();
	LOG(INFO) << "addOneInput success . streamId " << streamId << " hlsId " << hlsId << " url " << url;

	if (_hlsProtocolDataMan->addOneInput(hlsType, hlsId) != 0)
	{
		LOG(ERROR) << "_hlsProtocolDataMan->addOneInput failed streamId " << hlsId << " url " << url;
		_videoProcess->delOneInput(streamId);
		return -1;
	}
	*resStreamId = streamId;

	return 0;
}

unsigned long long DispatcherMan::getNextStreamId()
{
	return _nextStreamId;
}

void DispatcherMan::increateNextStreamId()
{
	++_nextStreamId;
}

SERVICE_INPUT_TYPE DispatcherMan::guessInputType(const std::string &url)
{
	auto res = SERVICE_INPUT_TYPE_UNKNOWN;

	// guess by url
	if (url.find("sino:") == 0) // suchuhui note : should trim the left space
	{
		res = SERVICE_INPUT_TYPE_NET_SINO;
	}
	else if (url.find("sip:") == 0)
	{
		res = SERVICE_INPUT_TYPE_NET_SIP;
	}
	else if (url.find("rtsp://") == 0)
	{
		res = SERVICE_INPUT_TYPE_NET_RTSP;
	}

	return res;
}

void DispatcherMan::debug()
{
}
