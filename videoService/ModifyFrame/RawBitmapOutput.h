#pragma once

#include <string>
#include "../StreamInput.h"

enum VpBmpType
{
	VpBmpTypeNone		=	0,		//	unknown type
	VpBmpTypeBgr24		=	1,		//	BRG 24 bit
	VpBmpTypeYuv420		=	2,		//	yuv 420
	VpBmpTypeDxva2Nv12  =	3,		//	directX video accelator 2 'nv12' format, using directX surface to store the decoded frame . 
	VpBmpTypeReconnect	=	10,		//	reconnect
	VpBmpTypeTimer		=	20,		//	timer
};

enum StreamControlNotify
{
	StreamControlNotifyNone		=	0,		//	unknown type
	StreamControlNotifyPause	=	1,		//	pause
	StreamControlNotifyResume	=	2,		//	resume after pause.
};

#define VP_COLOR_SIGNAL_NUM 8

// 解码原始像素帧后的回调类,用于数据分析。
class VpRawBitmapHandler {
public:
	//	释构函数
	virtual ~VpRawBitmapHandler() {};

	//	初始化
	//	返回	:	0			-	成功
	//				其它		-	失败
	//	参数	:	无
	virtual int init() = 0;

	//	收到原始像素帧
	//	返回	:	无
	//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
	//				userParam1	-	用户自定义参数1，与流id绑定
	//				bmpType		-	帧的颜色空间
	//				width		-	帧宽，像素单位
	//				height		-	帧高，像素单位
	//				timeBase	-	时间基
	//				pts			-	pts
	//				dts			-	dts
	//				timestamp	-	网络收帧时的timestamp.
	//				data		-	原始像素数据，如bgr24
	virtual int onFrame(unsigned long long id, void* userData, VpBmpType bmpType, VpFrameType frameType, int width, int height, int fps, VpMediaTimebase timeBase, long long pts, long long dts, long long timestamp, VpDataSmartPointer* data) = 0;

	//	判断当前是否需要解码原始像素帧。具体对象可根据配置返回是否需要解码。
	//	返回	:	true		-	需要解码
	//				false		-	不需要解码
	//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
	//				userParam1	-	用户自定义参数1，与流id绑定
	//				frameType	-	帧类型，是否为I帧
	//				pts			-	当前帧的pts
	//				dts			-	当前帧的dts
	virtual bool needFrame(unsigned long long id, void* userData, VpFrameType frameType, VpMediaTimebase timebase, long long pts, long long dts) = 0;

	//	获取大概的分析的时间间隔。
	//	返回	:	毫秒为单位的间隔,为0表示所有帧都需要分析（解码）
	//	参数	:	无
	virtual int getRoughFreq(unsigned long long id) = 0;

	//	分析时处理BITMAP数据是否只读
	//	返回	:	true		-	只读
	//				false		-	有写操作
	virtual bool isReadOnly() = 0;

	//	需要解码的原始像素帧的类型
	//	返回	:	VpBmpType
	//	参数	:	无
	virtual VpBmpType getBitmapType(unsigned long long id) = 0;

	//	流控制通知，如快进、定位、暂停等
	//	返回	:	无
	//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
	//				what		-	类型
	virtual void onStreamControl(unsigned long long id, StreamControlNotify what) = 0;

	//	释放某道流的所有缓冲数据
	//	返回	:	无
	//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
	virtual void releaseAllBuffer(unsigned long long id) = 0;
};

