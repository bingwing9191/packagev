#pragma once

#include "../StreamInput.h"
#include "../StreamMan.h"
#include "./BitmapHandlerGenerator.h"
#include "./ModifyFrameDllWrapper.h"
#include <list>
#include <thread> 
#include <mutex>
#include <map>

class DecodeMan;
class EncodeMan;

class OneModifyThreadParam
{
public:
    OneModifyThreadParam()
    {
        lastFrameReconnect = false;
        listDeposite = 0;
    }

    ~OneModifyThreadParam()
    {
    }

    bool lastFrameReconnect;
    int listDeposite;
};

class ModifyFrameManGenerator : public VpBitmapHandlerGenerator
{
public:
    ModifyFrameManGenerator()
    {
        handler = nullptr;
    }
    void setRawBitmapHandler(VpRawBitmapHandler* h)
    {
        handler = h;
    }

private:
    //	当新的媒体流被 创建时，该函数被调用，用于为该媒体流创建对应的VpRawBitmapHandler处理对象
    //	返回	:	有效队列 	-	必须设置有效队列
    //	    		空			-	非法值
    virtual std::vector<VpRawBitmapHandler*> makeHandler()
    {
        std::vector<VpRawBitmapHandler*> vec;
        vec.push_back(handler);
        return vec;
    }

    VpRawBitmapHandler* handler;
};

// the main logic for ModifyFrameMan is : 1 decode the h264 into bgr24, 2 modify the bgr24,  3 encode the bgr24 into h264, 4 send the h264 to MediaRecorderMan ( ModifyFrameMan::delegateStreamMan )
class ModifyFrameMan : public VpFrameHandler, public StreamMan, public VpRawBitmapHandler{
public:
	ModifyFrameMan();
	
	~ModifyFrameMan();
	
	int init(StreamMan* delegate, int videoEncodeGop);

	int start();

	void addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig& paramConfig, int userParam1);

	int delOneInput(unsigned long long taskId);

private:
    // VpFrameHandler实现的虚函数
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
	//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
	//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
	//				mediaType	-	媒体类型
	//				width		-	帧宽，像素单位
	//				height		-	帧高，像素单位
	//				fps			-	每秒钟的帧率
	//				timeBase	-	时间基
	//				bitRate		-	码率，单位kbit
	virtual void onMediaDescribe(unsigned long long id, void* userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe = 0);

	virtual void onClose(unsigned long long id, enum VpCloseReason reason);

	virtual void onConnect(unsigned long long id);

private:    
    // VpRawBitmapHandler实现的虚函数
    //	初始化
    //	返回	:	0			-	成功
    //				其它		-	失败
    //	参数	:	无
    virtual int init();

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
    virtual int onFrame(unsigned long long id, void* userData, VpBmpType bmpType, VpFrameType frameType, int width, int height, int fps, VpMediaTimebase timeBase, long long pts, long long dts, long long timestamp, VpDataSmartPointer* data);

    //	判断当前是否需要解码原始像素帧。具体对象可根据配置返回是否需要解码。
    //	返回	:	true		-	需要解码
    //				false		-	不需要解码
    //	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
    //				userParam1	-	用户自定义参数1，与流id绑定
    //				frameType	-	帧类型，是否为I帧
    //				pts			-	当前帧的pts
    //				dts			-	当前帧的dts
    virtual bool needFrame(unsigned long long id, void* userData, VpFrameType frameType, VpMediaTimebase timebase, long long pts, long long dts);

    //	获取大概的分析的时间间隔。
    //	返回	:	毫秒为单位的间隔,为0表示所有帧都需要分析（解码）
    //	参数	:	无
    virtual int getRoughFreq(unsigned long long id);

    //	分析时处理BITMAP数据是否只读
    //	返回	:	true		-	只读
    //				false		-	有写操作
    virtual bool isReadOnly();

    //	需要解码的原始像素帧的类型
    //	返回	:	VpBmpType
    //	参数	:	无
    virtual VpBmpType getBitmapType(unsigned long long id);

    //	流控制通知，如快进、定位、暂停等
    //	返回	:	无
    //	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
    //				what		-	类型
    virtual void onStreamControl(unsigned long long id, StreamControlNotify what);

    //	释放某道流的所有缓冲数据
    //	返回	:	无
    //	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
    virtual void releaseAllBuffer(unsigned long long id);
    
private:
    // ModifyFrameDll.h画完框后的回调函数
    //  图像处理完后的回调
    //	返回	:	当前没用到，返回为0即可。
    //	参数	:	handle              -   返回的句柄
    //              id                  -   流id号
    //              internal            -   内部数据
    static int __stdcall modifyFrameDone(frameData data);

private:
    DecodeMan* decodeMan;
    EncodeMan* encodeMan;
    StreamMan* delegateStreamMan;
    ModifyFrameManGenerator rawBmpHandlerGenerator;
    
    std::map<unsigned long long, OneModifyThreadParam*> mulStreamInfo;
    std::mutex lockThreadParam;    
};

