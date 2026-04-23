#include "glog/logging.h"
#include "./MediaDescriptionSaveMan.h"
#include "./Common.h"
#include <assert.h>

MediaDescriptionSaveMan::MediaDescriptionSaveMan()
{
}

MediaDescriptionSaveMan::~MediaDescriptionSaveMan()
{
}

int MediaDescriptionSaveMan::init()
{
	return 0;
}

int MediaDescriptionSaveMan::start()
{
	return 0;
}

void MediaDescriptionSaveMan::addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig &paramConfig, int userParam1)
{
	LOG(INFO) << "MediaDescriptionSaveMan::addOneInput " << id;

	// no need to add into mulStreamInfo, keep it simple .
}

int MediaDescriptionSaveMan::delOneInput(unsigned long long id)
{
	LOG(INFO) << "MediaDescriptionSaveMan::delOneInput " << id;

	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = mulStreamInfo.find(id);
	if (found != mulStreamInfo.end())
	{
		mulStreamInfo.erase(found);
		return 0;
	}
	else
	{
		LOG(INFO) << "not found stream id " << id;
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
int MediaDescriptionSaveMan::onFrame(unsigned long long id, void *userData,
									 VpFrameType frameType, long long pts, long long dts, long long timeStamp, long long offset, int quality, VpDataSmartPointer *data)
{
	return -1;
}

std::string mediaTypeToString(VpMediaType mediaType)
{
	std::string res("unknown");
	if (mediaType == VpMediaTypeH264)
	{
		res = "h264";
	}
	else if (mediaType == VpMediaTypeH265)
	{
		res = "h265";
	}
	return res;
}

//	媒体描述
//	返回	:	无
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
//				mediaType	-	媒体类型
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				fps			-	每秒钟的帧率
//				timeBase	-	时间基
//				bitRate		-	码率，单位kbit
void MediaDescriptionSaveMan::onMediaDescribe(unsigned long long id, void *userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe)
{
	LOG(INFO) << "MediaDescriptionSaveMan::onMediaDescribe id " << id << " mediaType " << mediaTypeToString(mediaType) << " width " << width << " height " << height << " fps " << fps << " bitRate " << bitRate << " timebase (" << timebase.num << "/" << timebase.den << ")";

	std::lock_guard<std::mutex> lck(lockCommon);

	MediaDescriptionItem item;
	item.userData = userData;
	item.mediaType = mediaType;
	item.width = width;
	item.height = height;
	item.fps = fps;
	item.timebase = timebase;
	item.bitRate = bitRate;

	mulStreamInfo[id] = item;
}

int MediaDescriptionSaveMan::getDescription(unsigned long long id, MediaDescriptionItem &item)
{
	std::lock_guard<std::mutex> lck(lockCommon);

	auto found = mulStreamInfo.find(id);
	if (found != mulStreamInfo.end())
	{
		item = found->second;
		return 0;
	}
	else
	{
		return -1;
	}
}

void MediaDescriptionSaveMan::onClose(unsigned long long id, enum VpCloseReason reason)
{
}

void MediaDescriptionSaveMan::onConnect(unsigned long long id)
{
}
