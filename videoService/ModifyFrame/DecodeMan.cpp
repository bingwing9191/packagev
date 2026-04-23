#include "glog/logging.h" 
#include "./DecodeMan.h"
///#include "./Common.h"
#include <assert.h>
#include "./Common/Utility.h"

DecodeMan::DecodeMan()
{
	bmpHandlerGenerator = NULL;
}

DecodeMan::~DecodeMan()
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

int DecodeMan::init()
{
	return 0;
}

int DecodeMan::start()
{
	return 0;
}

void DecodeMan::addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig& paramConfig, int userParam1)
{
	LOG(INFO) << "DecodeMan::addOneInput " << id;

	std::lock_guard<std::mutex> lck(lockThreadParam);

	if (mulStreamInfo.find(id) != mulStreamInfo.end())
	{
		LOG(WARNING) << "DecodeMan::addOneInput, mulStreamInfo already existings " << id;
		return;
	}

	OneDecodeThreadParam* threadParam = new OneDecodeThreadParam;
	if (threadParam == nullptr)
	{
		return;
	}
	threadParam->cameraId = cameraId;
    threadParam->userData = nullptr;

	threadParam->decodeMan = this;
	threadParam->decoder.setBmpHandlerGenerator(bmpHandlerGenerator);	
		
	///auto hwnd = paramConfig.getValueByKey(PARAM_CONFIG_KEY_PLAYER_HWND, false);
    threadParam->hwnd = 0; /// strtoull(hwnd.c_str(), nullptr, 10);

    std::string deocodeHardware = "0";// paramConfig.getValueByKey(PARAM_CONFIG_KEY_DEOCDE_HARDWARE_OPTION, false);
	auto what = strtoul(deocodeHardware.c_str(), nullptr, 10);
	switch (what)
	{
	case 0:
		threadParam->deocdeHardwareOption = DecodeHardwareOptionAlwaysSoftware;
		break;
	case 1:
		threadParam->deocdeHardwareOption = DecodeHardwareOptionAllowHardware;
		break;
	case 2:
		threadParam->deocdeHardwareOption = DecodeHardwareOptionAllowHardwareDxva2;
		break;
	default:
		LOG(WARNING) << " not set correctly , use default software decoder . the user input value is " << deocodeHardware;
		break;
	}

	mulStreamInfo[id] = threadParam;
}

int DecodeMan::delOneInput(unsigned long long id)
{
	LOG(INFO) << "DecodeMan::delOneInput " << id;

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
				threadParam->decoder.setAlive(false);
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

void DecodeMan::setBmpHandlerGenerator(VpBitmapHandlerGenerator* handlerGenerator)
{
	bmpHandlerGenerator = handlerGenerator;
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
int DecodeMan::onFrame(unsigned long long id, void* userData,
	VpFrameType frameType, long long pts, long long dts, long long timeStamp, long long offset, int quality, VpDataSmartPointer* data)
{
	if (data == NULL || data->getData() == NULL || data->getDataLen() == 0)
	{
		assert(false);
		return -2;
	}

	fixDamagedTimestamp(dts);
	fixDamagedTimestamp(pts);

	std::lock_guard<std::mutex> lck(lockThreadParam);

	OneDecodeThreadParam* threadParam = nullptr;
	auto it = mulStreamInfo.find(id);
	if (it != mulStreamInfo.end())
		threadParam = it->second;

	if (threadParam == nullptr || threadParam->thread == nullptr)
	{
		return -2; // it would happen in the real circumstance , but it should not happen in the examination phase
	}

	data->refer();
		
	if (frameType == VpFrameTypeIFrame)			
		LOG(INFO) << " prepare to put iframe to decoder, streamId " << threadParam->cameraId << " taskId " << id << " pts " << pts << " timeStamp " << timeStamp;

	DecodeItem item;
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
void DecodeMan::onMediaDescribe(unsigned long long id, void* userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe)
{
	LOG(INFO) << "DecodeMan::onMediaDescribe id " << id << " mediaType " << mediaType << " width " << width << " height " << height << " fps " << fps << " bitRate " << bitRate;

	std::lock_guard<std::mutex> lck(lockThreadParam);

	OneDecodeThreadParam* threadParam = nullptr;
	auto it = mulStreamInfo.find(id);
	if (it == mulStreamInfo.end())
	{
		LOG(WARNING) << "DecodeMan::onMediaDescribe not found streamid " << id;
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
		LOG(INFO) << " DecodeMan::onMediaDescribe invoked twice " << id; // could happen in the real circumstance especially drawing stream from network ( such as rtsp ), such as the network layer ( ffmpeg ) reconnect the stream .

		if (compensateSendDescribe == 1)
		{
			LOG(INFO) << "MediaRecorderMan::onMediaDescribe invoked twice , ignore it" << id;
			return;
		}
		else
		{
			// assert(false); // could happen in the real circumstance especially drawing stream from network ( such as rtsp ), such as the network layer ( ffmpeg ) reconnect the stream .
			// the reconnect happens , notify the record thread . 
			DecodeItem item;
			item.frameType = VpFrameTypeReconnect;

			threadParam->lock();
			threadParam->decodeItems.push_back(item);
			threadParam->unlock();

			return; // the stream has already set
		}
		return; // the stream has already set
	}

	if (threadParam->decoder.initParam(mediaType, threadParam->cameraId, threadParam->userData, width, height, timebase, fps, threadParam->deocdeHardwareOption, nullptr, threadParam->hwnd) != 0) // suchuhui note : the codecContext is not passed from the stream input . 
	{
		return;
	}

	threadParam->decoder.setAlive(true);
	threadParam->thread = new std::thread(threadDecode, threadParam);
	if (threadParam->thread == nullptr)
	{
		return;
	}
}

void DecodeMan::threadDecode(OneDecodeThreadParam* threadParam)
{
	long long decodeDuration = 0;
	long long decodeCount = 0;
	bool frameDiscoutinue = false;

	for (; threadParam->decoder.isAlive();)
	{
		std::list<DecodeItem> items;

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
				LOG(WARNING) << "list deposite , drop all . streamId " << threadParam->cameraId << " size " << items.size();
				drop = 2;
			}
			else
			{
				LOG(WARNING) << "list deposite , drop p-frames . streamId " << threadParam->cameraId << " size " << items.size();
				drop = 1;
			}
		}

		bool statisticComputed = false;
		int stRemain = items.size();
		long long start, end;
		for (std::list<DecodeItem>::iterator i = items.begin(); i != items.end(); ++i)
		{
			if (threadParam->decoder.isAlive() == false)
			{
				if (i->data)
					i->data->defer();
				continue;
			}

			if (i->frameType == VpFrameTypeReconnect) // VpFrameTypeReconnect will never drop
			{
				frameDiscoutinue = true;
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

			start = gettimeofday();
			int maxQueueSize = threadParam->decoder.decode(*i);
			end = gettimeofday();
			if (end - start > 40)
				LOG(WARNING) << "decode delay ,duration " << end - start;
			decodeDuration += (end - start);
			decodeCount++;

			if (decodeCount > 25)
			{
				LOG(INFO) << " average decode duration " << decodeDuration / decodeCount;
				decodeDuration = 0;
				decodeCount = 0;
			}

			if (i->data)
				i->data->defer();

			stRemain--;
			threadParam->frameDepositeStatistic = maxQueueSize + stRemain;
			statisticComputed = true;
		}

		if (statisticComputed == false)
		{
			threadParam->frameDepositeStatistic = threadParam->decoder.getDepositeQueueSize();
		}

		int sleep = 0;
		if (items.size() < 2)
			sleep = 10;
        if (sleep > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep));
        }

		if (drop > 0)
			frameDiscoutinue = true;
	}

	LOG(WARNING) << "exit DecodeMan::threadDecode " << threadParam->cameraId;
}

void DecodeMan::onClose(unsigned long long id, enum VpCloseReason reason)
{

}

void DecodeMan::onConnect(unsigned long long id)
{

}

OneDecodeThreadParam::OneDecodeThreadParam()
{
	cameraId = 0;
	userData = nullptr;
	decodeMan = nullptr;
	thread = nullptr;
	frameDepositeStatistic = 0;
	deocdeHardwareOption = DecodeHardwareOptionAlwaysSoftware;
}

OneDecodeThreadParam::~OneDecodeThreadParam()
{
	LOG(INFO) << " decodeItems size " << decodeItems.size();

	// no need to lock.
	for (std::list<DecodeItem>::iterator i = decodeItems.begin(); i != decodeItems.end(); ++i)
	{
		if (i->data)
			i->data->defer();
	}

	decodeItems.clear();
}

void OneDecodeThreadParam::lock()
{
	lockCommon.lock();
}

void OneDecodeThreadParam::unlock()
{
	lockCommon.unlock();
}