#include "glog/logging.h"
#include "./StreamSubscribeMan.h"
#include "./Common/Utility.h"

// finished review .
StreamSubscribeMan::StreamSubscribeMan()
{
	videoProcess = nullptr;
	hlsProtocolDataMan = nullptr;
	thread = nullptr;
	threadAlive = false;
	nextStreamId = 100;
}

StreamSubscribeMan::~StreamSubscribeMan()
{
	if (thread)
	{
		threadAlive = false;
		thread->join();
		delete thread;
		thread = nullptr;
	}

	std::lock_guard<std::mutex> lck(lockCommon);
	for (auto v = subscribeItems.begin(); v != subscribeItems.end(); ++v)
	{
		LOG(INFO) << "stop one stream . streamId " << v->first << " url " << v->second.url;
		videoProcess->delOneInput(v->second.streamId);
		hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, v->first);
	}
	subscribeItems.clear();
}

unsigned long long StreamSubscribeMan::getNextStreamId()
{
	return nextStreamId;
}

void StreamSubscribeMan::increateNextStreamId()
{
	++nextStreamId;
}

int StreamSubscribeMan::init(VideoProcessService *vp, HlsProtocolDataMan *hls)
{
	videoProcess = vp;
	hlsProtocolDataMan = hls;

	threadAlive = true;
	thread = new std::thread(threadCheckTimeout, this);
	if (thread == nullptr)
	{
		return -1;
	}

	return 0;
}

void StreamSubscribeMan::closeStream(HlsId hlsId)
{
	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = subscribeItems.find(hlsId);
	if (found != subscribeItems.end())
	{
		LOG(INFO) << "close stream " << hlsId;
		videoProcess->delOneInput(found->second.streamId);
		hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, hlsId);
		subscribeItems.erase(found);
	}
	else
		LOG(WARNING) << "not found stream, can't close " << hlsId;
}

int StreamSubscribeMan::subscribeStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string &url)
{
	if (videoProcess == nullptr || hlsProtocolDataMan == nullptr)
	{
		LOG(ERROR) << "not inited yet";
		return -1;
	}
	if (hlsId.empty())
	{
		LOG(WARNING) << "wrong stream hlsId " << hlsId;
		return -1;
	}

	std::lock_guard<std::mutex> lck(lockCommon); // suchuhui note : use read-write lock instead, the cost is locking twice , first read lock and second write lock .

	auto found = subscribeItems.find(hlsId);
	if (found == subscribeItems.end())
	{
		if (url.empty())
		{
			LOG(ERROR) << "empty url . hlsType " << hlsType << " streamId " << hlsId;
			return -2;
		}
		return addOneStream(hlsType, hlsId, url);
	}
	else
	{
		if (url.empty() == false && found->second.url != url)
		{
			LOG(WARNING) << "url differrent "
						 << " former " << found->second.url << " new url " << url << " shutdown the former ";
			videoProcess->delOneInput(found->second.streamId);
			hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, hlsId);
			subscribeItems.erase(hlsId);

			return addOneStream(hlsType, hlsId, url);
		}
		else
		{
			LOG(INFO) << "subscribeStream , keep alive . "
					  << "hlsType " << hlsType << " streamId " << hlsId << " url " << url;
			found->second.lastActive = gettimeofday() / 1000;
			return 0;
		}
	}
}

int StreamSubscribeMan::getStreamState(std::map<HlsId, enum VpStreamState> &state)
{
	state.clear();

	std::map<HlsId, unsigned long long> hlsIdToStreamId;
	{
		std::lock_guard<std::mutex> lck(lockCommon);
		for (auto &v : subscribeItems)
		{
			hlsIdToStreamId[v.first] = v.second.streamId;
		}
	}

	std::vector<unsigned long long> ids;
	for (auto v : hlsIdToStreamId)
	{
		ids.push_back(v.second);
	}

	std::map<unsigned long long, enum VpStreamState> stState;
	videoProcess->getStreamState(ids, stState);

	for (auto v : hlsIdToStreamId)
	{
		auto streamId = v.second;
		auto found = stState.find(v.second);
		if (found != stState.end())
		{
			state[v.first] = found->second;
		}
		else
		{
			LOG(WARNING) << "unexpected " << v.first; // but in ar rare case, it could happen because the lock out of StreamSubscribeMan::lockCommon.
			state[v.first] = VpStreamStateNone;
		}
	}

	if (state.size() > 0)
		return 0;
	else
		return -1;
}

int StreamSubscribeMan::getOutputStreamState(std::map<HlsId, enum VpStreamState> &state)
{
	state.clear();

	std::map<HlsId, unsigned long long> hlsIdToStreamId;
	{
		std::lock_guard<std::mutex> lck(lockCommon);
		for (auto &v : subscribeItems)
		{
			hlsIdToStreamId[v.first] = v.second.streamId;
		}
	}

	std::vector<unsigned long long> ids;
	for (auto v : hlsIdToStreamId)
	{
		ids.push_back(v.second);
	}

	std::map<unsigned long long, enum VpStreamState> stState;
	videoProcess->getOutputStreamState(ids, stState);

	for (auto v : hlsIdToStreamId)
	{
		auto streamId = v.second;
		auto found = stState.find(v.second);
		if (found != stState.end())
		{
			state[v.first] = found->second;
		}
		else
		{
			LOG(WARNING) << "unexpected " << v.first; // but in ar rare case, it could happen because the lock out of StreamSubscribeMan::lockCommon.
			state[v.first] = VpStreamStateNone;
		}
	}

	if (state.size() > 0)
		return 0;
	else
		return -1;
}

int StreamSubscribeMan::addOneStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string &url)
{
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
	if (videoProcess->addOneInput(streamId, streamId, url, inputType, noneConfig, vsdkConfig, tasksType) != 0)
	{
		LOG(ERROR) << "addOneInput failed streamId " << hlsId << " url " << url;
		hlsProtocolDataMan->delOneInput(hlsType, hlsId);
		return -1;
	}
	increateNextStreamId();
	LOG(INFO) << "addOneInput success . streamId " << streamId << " hlsId " << hlsId << " url " << url;

	hlsProtocolDataMan->addOneInput(hlsType, hlsId);

	SubscribeItem item;
	item.lastActive = gettimeofday() / 1000;
	item.url = url;
	item.streamId = streamId;
	subscribeItems[hlsId] = item;

	return 0;
}

void StreamSubscribeMan::threadCheckTimeout(StreamSubscribeMan *threadParam)
{
	int lastProcess = (int)(gettimeofday() / 1000);
	for (; threadParam->threadAlive;)
	{
		int now = (int)(gettimeofday() / 1000);
		if (now - lastProcess >= 5)
		{
			lastProcess = now;
			std::lock_guard<std::mutex> lck(threadParam->lockCommon);

			for (auto v = threadParam->subscribeItems.begin(); v != threadParam->subscribeItems.end();)
			{
				if (now - v->second.lastActive > 20)
				{
					LOG(INFO) << "timeout stream . streamId " << v->first << " url " << v->second.url;
					threadParam->videoProcess->delOneInput(v->second.streamId);
					threadParam->hlsProtocolDataMan->delOneInput(PROTOCOL_HLS_TYPE_NONE, v->first);

					auto former = v;
					++v;
					threadParam->subscribeItems.erase(former);
				}
				else
				{
					++v;
				}
			}
		}

		std::this_thread::sleep_for(std::chrono::seconds(1)); // just sleep 1 second for letting the thread exit quickly .
	}
	LOG(INFO) << "quit thread threadCheckTimeout";
}

SERVICE_INPUT_TYPE StreamSubscribeMan::guessInputType(const std::string &url)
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