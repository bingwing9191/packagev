#ifndef STREAM_SUBSCRIBE_MAN_H_
#define STREAM_SUBSCRIBE_MAN_H_

#include <string>
#include <mutex>
#include <map>
#include "./videoService/VideoProcessService.h"
#include "./HlsCore/HlsProtocolDataMan.h"
#include "CommonType.h"

class SubscribeItem 
{
public:
	SubscribeItem()
	{		
		lastActive = 0;
		streamId = 0;
	}

	unsigned long long streamId;
	std::string url;
	int lastActive;
};

class StreamSubscribeMan 
{
public:
	StreamSubscribeMan();

	~StreamSubscribeMan();

	int init(VideoProcessService* vp, HlsProtocolDataMan* hls);	

	// subscribe stream and keep alive, StreamSubscribeMan will shutdown the corresponding stream if the stream is time-out , 
	int subscribeStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string& url);

	int getStreamState(std::map<HlsId, enum VpStreamState> &state);

	int getOutputStreamState(std::map<HlsId, enum VpStreamState> &state);

	void closeStream(HlsId hlsId);

private:
	static void threadCheckTimeout(StreamSubscribeMan* threadParam);

	static SERVICE_INPUT_TYPE guessInputType(const std::string& url);

	int addOneStream(PROTOCOL_HLS_TYPE hlsType, HlsId hlsId, const std::string& url);

	unsigned long long getNextStreamId();

	void increateNextStreamId();

private:
	std::mutex lockCommon;
	std::map<HlsId, SubscribeItem> subscribeItems;

	VideoProcessService* videoProcess;
	HlsProtocolDataMan* hlsProtocolDataMan;
	std::thread* thread;
	bool threadAlive;
	unsigned long long nextStreamId;
};

#endif