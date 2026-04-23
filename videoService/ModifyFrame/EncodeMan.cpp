#include "glog/logging.h" 
#include "./EncodeMan.h"
///#include "./Common.h"
#include <assert.h>
#include "./Common/Utility.h"
#include "../StreamInput/OVpDataSmartPointer.h"

EncodeMan::EncodeMan()
{
    delegateStreamMan = nullptr;
    videoEncodeGopMs = 1000;
}

EncodeMan::~EncodeMan()
{
	std::vector<unsigned long long> ids;
	lockThreadParam.lock();
	for (auto i : mulStreamInfo)
	{
		ids.push_back(i.first);
	}
	lockThreadParam.unlock();

	for (auto i : ids)
	{
		delOneInput(i);
	}
}

int EncodeMan::init(StreamMan* delegate, int videoEncodeGop)
{
    delegateStreamMan = delegate;
    videoEncodeGopMs = videoEncodeGop;
	return 0;
}

int EncodeMan::start()
{
	return 0;
}

void EncodeMan::addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig& paramConfig, int userParam1)
{
	LOG(INFO) << "EncodeMan::addOneInput " << id;

	std::lock_guard<std::mutex> lck(lockThreadParam);

	if (mulStreamInfo.find(id) != mulStreamInfo.end())
	{
		LOG(WARNING) << "EncodeMan::addOneInput, mulStreamInfo already existings " << id;
		return;
	}

	OneEncodeThreadParam* threadParam = new OneEncodeThreadParam;
	if (threadParam == nullptr)
	{
		return;
	}
	threadParam->cameraId = cameraId;
    threadParam->userData = nullptr;

	threadParam->encodeMan = this;

	mulStreamInfo[id] = threadParam;
}

int EncodeMan::delOneInput(unsigned long long id)
{
	LOG(INFO) << "EncodeMan::delOneInput " << id;

	std::lock_guard<std::mutex> lck(lockThreadParam);

	auto it = mulStreamInfo.find(id);
	if (it != mulStreamInfo.end())
	{
		auto threadParam = it->second;
		if (threadParam != nullptr)
		{
			if (threadParam->thread != nullptr)
			{
				LOG(INFO) << " ready to wait thread " << id;
				threadParam->encoder.setAlive(false);
				threadParam->thread->join();
				delete threadParam->thread;
				LOG(INFO) << " end wait thread " << id;
			}

			delete threadParam;
			LOG(INFO) << " done delete threadParam" << id;
		}
		else
		{
			LOG(WARNING) << " threadParam nullptr " << id;
		}
		mulStreamInfo.erase(id);

		return 0;
	}
	else
	{
		LOG(INFO) << " mulStreamInfo not found " << id;
		return -1;
	}
}

//	收到媒体帧时的回调函数，由调用方实现。
//	返回	:	待处理的帧的数量。调用方根据该返回值来判断当前的负载。
//				>	0		-	待处理的帧的数量
//				-1			-	VpFrameHandler没有处理到该帧
//				-2			-	异常错误
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
//				frameType	-	帧类型
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				pts			-	pts
//				dts			-	dts
//				timeStamp	-	接收网络帧时的timestamp
//				offset		-	当前的偏移，-1代表无效
//				data		-	编码数据，如h264
int EncodeMan::onFrame(unsigned long long id, void* userData,
	VpFrameType frameType, long long pts, long long dts, long long timeStamp, long long offset, int quality, VpDataSmartPointer* data)
{
	if ((data == NULL || data->getData() == NULL || data->getDataLen() == 0) && frameType != VpFrameTypeReconnect) // VpFrameTypeReconnect will also put into threadParam->decodeItems
	{
		assert(false);
		return -2;
	}

	fixDamagedTimestamp(dts);
	fixDamagedTimestamp(pts);

	std::lock_guard<std::mutex> lck(lockThreadParam);

	OneEncodeThreadParam* threadParam = nullptr;
	auto it = mulStreamInfo.find(id);
	if (it != mulStreamInfo.end())
		threadParam = it->second;

	if (threadParam == nullptr || threadParam->thread == nullptr)
	{
		return -2; // it would happen in the real circumstance , but it should not happen in the examination phase
	}

    if (data)
	    data->refer();
		
	if (frameType == VpFrameTypeIFrame)			
		LOG(INFO) << " prepare to put iframe to encooder, streamId " << threadParam->cameraId << " taskId " << id << " pts " << pts << " timeStamp " << timeStamp;

	EncodeItem item;    
	item.data = data;
	item.dts = dts;
	item.pts = pts;
	item.timeStamp = timeStamp;
	item.frameType = frameType;

	int ret = 0;

	threadParam->lock();
	threadParam->decodeItems.push_back(item);
	threadParam->inputDepositeStatistic = threadParam->decodeItems.size();
	ret = threadParam->frameDepositeStatistic + threadParam->inputDepositeStatistic;

	threadParam->unlock();

	return ret;
}

enum VideoQuality
{
    kVideoQuality_LowBandwidth = 30, //50,   // 0.5%压缩率 极速   （704*576 15帧/S 平均20K/s）
    kVideoQuality_Smooth = 50, //70,   // 0.7%压缩率 流畅   （704*576 15帧/S 平均26K/s）
    kVideoQuality_Balanced = 70, //90,   // 0.9%压缩率 适中   （704*576 15帧/S 平均33K/s）
    kVideoQuality_MediumQuality = 90, //110,  // 1.1%压缩率 中质量  （704*576 15帧/S 平均43K/s）
    kVideoQuality_HighQuality = 110 //130   // 1.3%压缩率 高质量  （704*576 15帧/S 平均52K/s）
};

int guessBitrate(int img_width, int img_height, float frame_rate, enum VideoQuality video_quality)
{
    assert(img_width > 0);
    assert(img_height > 0);
    assert(frame_rate > 0.0f);
    assert(kVideoQuality_LowBandwidth <= video_quality && video_quality <= kVideoQuality_HighQuality);

    //return (uint32_t)((img_width * img_height * 3 / 2) * video_quality * 8 * frame_rate / 10000);
    return (uint32_t)(((img_width * img_height * 3 / 2) * video_quality / 10000.0f) * 8 * frame_rate);
}

//	媒体描述
//	返回	:	无
//	参数	:		id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
//				mediaType	-	媒体类型
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				fps			-	每秒钟的帧率
//				timeBase	-	时间基
//				bitRate		-	码率，单位kbit
//				codecpar	-	解码器需要的信息
void EncodeMan::onMediaDescribe(unsigned long long id, void* userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe)
{
	LOG(INFO) << "EncodeMan::onMediaDescribe id " << id << " mediaType " << mediaType << " width " << width << " height " << height << " fps " << fps << " bitRate " << bitRate;

	std::lock_guard<std::mutex> lck(lockThreadParam);

	OneEncodeThreadParam* threadParam = nullptr;
	auto it = mulStreamInfo.find(id);
	if (it == mulStreamInfo.end())
	{
		LOG(WARNING) << "EncodeMan::onMediaDescribe not found streamid " << id;
		return;
	}
	threadParam = it->second;

	if (threadParam == nullptr)
	{
		LOG(ERROR) << "unexpected flow " << id;
		return;
	}

	if (threadParam->thread)
	{
		LOG(INFO) << " EncodeMan::onMediaDescribe invoked twice " << id; // could happen in the real circumstance especially drawing stream from network ( such as rtsp ), such as the network layer ( ffmpeg ) reconnect the stream .

		if (compensateSendDescribe == 1)
		{
			LOG(INFO) << "MediaRecorderMan::onMediaDescribe invoked twice , ignore it" << id;
			return;
		}
		else
		{
			// assert(false); // could happen in the real circumstance especially drawing stream from network ( such as rtsp ), such as the network layer ( ffmpeg ) reconnect the stream .
			// the reconnect happens , notify the record thread . 
			EncodeItem item;
			item.frameType = VpFrameTypeReconnect;

			threadParam->lock();
			threadParam->decodeItems.push_back(item);
			threadParam->unlock();

			return; // the stream has already set
		}
		return; // the stream has already set
	}

    bitRate = guessBitrate(width, height, fps, kVideoQuality_HighQuality);
    if (threadParam->encoder.init(AVCodecType_H264, 0, fps, bitRate, width, height, videoEncodeGopMs, false) != 0)
    {
        LOG(ERROR) << "threadParam->decoder.init failed";
        return;
    }

	threadParam->encoder.setAlive(true);
	threadParam->thread = new std::thread(threadEncode, threadParam);
	if (threadParam->thread == nullptr)
	{
		return;
	}
}

void EncodeMan::threadEncode(OneEncodeThreadParam* threadParam)
{
	long long decodeDuration = 0;
	long long decodeCount = 0;
	bool frameDiscoutinue = false;

	for (; threadParam->encoder.isAlive();)
	{
		std::list<EncodeItem> items;

		threadParam->lock();
		threadParam->decodeItems.swap(items);
		threadParam->frameDepositeStatistic += items.size();
		threadParam->inputDepositeStatistic = 0;
		threadParam->unlock();

		int drop = 0;
		if (items.size() > 10)
		{
			if (items.size() > 25)
			{
				LOG(WARNING) << "list deposite , drop all " << items.size();
				drop = 2;
			}
			else
			{
				LOG(WARNING) << "list deposite , drop p-frames" << items.size();
				drop = 1;
			}
		}

		bool statisticComputed = false;
		int stRemain = items.size();
		long long start, end;
		for (std::list<EncodeItem>::iterator i = items.begin(); i != items.end(); ++i)
		{
			if (threadParam->encoder.isAlive() == false)
			{
				if (i->data)
					i->data->defer();
				continue;
			}

			if (i->frameType == VpFrameTypeReconnect) // VpFrameTypeReconnect will never drop
			{
				frameDiscoutinue = true; // suchui note : the encode logic has no need to concern about the if the frames continues or not 
			}
			else
			{
				if (drop > 0)
				{
					if (drop == 1)
					{
						if (i->frameType == VpFrameTypeCommonFrame)
						{
							// suchuhui note : need to compute the queue statistic
							if (i->data)
								i->data->defer();
							stRemain--;
							continue;
						}
					}
					else
					{
						if (i->data)
							i->data->defer();
						stRemain--;
						continue;
					}
				}
				else
				{
					if (frameDiscoutinue)
					{
						if (i->frameType == VpFrameTypeCommonFrame)
						{
							if (i->data)
								i->data->defer();
							stRemain--;
							continue;
						}
						else
						{
							frameDiscoutinue = false;
						}
					}
				}
			}

            if (i->frameType == VpFrameTypeReconnect)
            {                                
                LOG(INFO) << "threadEncode VpFrameTypeReconnect " << threadParam->cameraId;
                threadParam->encodeMan->pushEncodePacketToDelegate(threadParam->cameraId, i->frameType, i->pts, i->dts, i->timeStamp, nullptr);
            }
            else 
            {
                AVPacket* encodePacket = av_packet_alloc();
                av_init_packet(encodePacket);
                encodePacket->data = NULL;    // packet data will be allocated by the encoder
                encodePacket->size = 0;

                unsigned char** plane = (unsigned char**)i->data->getData();
                char* bmpData = (char*)plane[0];

                start = gettimeofday();
                int maxQueueSize = 0;
                if (threadParam->encoder.encodeRgb(PIX_FMT_BGR24, bmpData, encodePacket) != 0)
                {
                    LOG(ERROR) << "encoder.encodeRgb failed " << i->data->getDataLen();
                    if (i->data)
                        i->data->defer();
                    stRemain--;
                    continue;
                }
                i->frameType = (encodePacket->flags == AV_PKT_FLAG_KEY ? VpFrameTypeIFrame : VpFrameTypeCommonFrame);
                ///LOG(INFO) << "encoder.encodeRgb frame type " << i->frameType;

                end = gettimeofday();
                if (end - start > 40)
                    LOG(WARNING) << "encode delay ,duration " << end - start;
                decodeDuration += (end - start);
                decodeCount++;

                if (decodeCount > 25)
                {
                    LOG(INFO) << " average encode duration " << decodeDuration / decodeCount;
                    decodeDuration = 0;
                    decodeCount = 0;
                }

                auto now = gettimeofday();
                if (now - i->timeStamp > 100)
                    LOG(INFO) << " list delay " << i->pts << " " << i->dts << " delay " << now - i->timeStamp;

                if (i->data)
                    i->data->defer();
                threadParam->encodeMan->pushEncodePacketToDelegate(threadParam->cameraId, i->frameType, i->pts, i->dts, i->timeStamp, encodePacket);

                stRemain--;
                threadParam->frameDepositeStatistic = maxQueueSize + stRemain;
                statisticComputed = true;
            }
		}

		if (statisticComputed == false)
		{
            threadParam->frameDepositeStatistic = 0;// threadParam->decoder.getDepositeQueueSize();
		}

		int sleep = 0;
		if (items.size() < 2)
			sleep = 10;
        if (sleep > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep));
        }

		if (drop > 0)
			frameDiscoutinue = true; // suchui note : the encode logic has no need to concern about the if the frames continues or not 
	}

	LOG(WARNING) << "exit EncodeMan::threadDecode " << threadParam->cameraId;
}

void EncodeMan::pushEncodePacketToDelegate(unsigned long long id, VpFrameType frameType, long long pts, long long dts, long long timeStamp, AVPacket* packet)
{
    auto delegate = delegateStreamMan;
    VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(delegate);
    if (handler == nullptr)
    {
        LOG(ERROR) << "delegateStreamMan is nullptr";
        return;
    }       

    OVpDataSmartPointer *sp = nullptr;
    if (packet)
    {
        sp = new OVpDataSmartPointer();
        sp->setPacket(packet);
    }    
    handler->onFrame(id, nullptr, frameType, pts, dts, timeStamp, 0, 100, sp);
    if (sp)
        sp->defer();
}

void EncodeMan::onClose(unsigned long long id, enum VpCloseReason reason)
{

}

void EncodeMan::onConnect(unsigned long long id)
{

}

OneEncodeThreadParam::OneEncodeThreadParam()
{
	cameraId = 0;
	userData = nullptr;
	encodeMan = nullptr;
	thread = nullptr;
	frameDepositeStatistic = 0;
}

OneEncodeThreadParam::~OneEncodeThreadParam()
{
	LOG(INFO) << " decodeItems size " << decodeItems.size();

	// no need to lock.
	for (std::list<EncodeItem>::iterator i = decodeItems.begin(); i != decodeItems.end(); ++i)
	{
		if (i->data)
			i->data->defer();
	}

	decodeItems.clear();
}

void OneEncodeThreadParam::lock()
{
	lockCommon.lock();
}

void OneEncodeThreadParam::unlock()
{
	lockCommon.unlock();
}