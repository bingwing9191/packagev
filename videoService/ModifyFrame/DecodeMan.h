#pragma once

#include "../StreamInput.h"
#include "../StreamMan.h"
#include "./FrameDecoder.h"
#include "BitmapHandlerGenerator.h"
#include <list>

#include <thread> 
#include <mutex>
#include <map>

class DecodeMan;

class OneDecodeThreadParam
{
public:
	OneDecodeThreadParam();

	~OneDecodeThreadParam();

	void lock();

	void unlock();

	unsigned long long cameraId;
	void* userData;
	FrameDecoder decoder;
	DecodeMan* decodeMan;	
	std::list<DecodeItem> decodeItems;
	std::thread* thread;
	int frameDepositeStatistic;
	int inputDepositeStatistic;
	int decodeDepositeStatistic;
	DecodeHardwareOption deocdeHardwareOption;
	unsigned long long hwnd;

private:
	std::mutex lockCommon;
};

// decode man
class DecodeMan : public VpFrameHandler, public StreamMan {
public:
	DecodeMan();
	
	~DecodeMan();
	
	int init();

	int start();

	void setBmpHandlerGenerator(VpBitmapHandlerGenerator* handlerGenerator);

	void addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig& paramConfig, int userParam1);

	int delOneInput(unsigned long long id);

private:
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
	virtual int onFrame(unsigned long long id, void* userData,
		VpFrameType frameType, long long pts, long long dts, long long timeStamp, long long offset, int quality, VpDataSmartPointer* data);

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
	virtual void onMediaDescribe(unsigned long long id, void* userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe = 0);

	virtual void onClose(unsigned long long id, enum VpCloseReason reason);

	virtual void onConnect(unsigned long long id);

	static void threadDecode(OneDecodeThreadParam* threadParam);

private:
	std::map<unsigned long long, OneDecodeThreadParam*> mulStreamInfo;
	std::mutex lockThreadParam;

	VpBitmapHandlerGenerator* bmpHandlerGenerator;
};

