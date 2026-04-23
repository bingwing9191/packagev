#ifndef OVPAVFRAMESMARTPOINTER_H
#define OVPAVFRAMESMARTPOINTER_H

#include "../VpDataSmartPointer.h"
#include <atomic>

extern "C"
{
#include "libavcodec/avcodec.h"
}

class OVpAvframeSmartPointer : public VpDataSmartPointer
{
public:
    OVpAvframeSmartPointer();
    virtual ~OVpAvframeSmartPointer();

    //	获取媒体数据
    //	返回	:	媒体数据
    //	参数	:	无
    virtual char* getData();

    //	获取媒体数据长度
    //	返回	:	媒体数据长度
    //	参数	:	无
    virtual int getDataLen();

	//	获取总体行长度
	//	返回	:	行长度
	//	参数	:	无
	virtual int* getDataLinesize();

	// 获取lineSize数组
	virtual int* getDataLinesizeSignal();

    //	增加引用计数
    //	返回	:	无
    //	参数	:	无
    virtual void refer();

    //	减少引用计数。当引用计数为0时，VpDataSmartPointer负责释放内部资源。
    //	返回	:	无
    //	参数	:	无
    virtual void defer();

	void setPacket(AVFrame *pkt, int len, int free);

private:
    std::atomic<int> ref;
	AVFrame* pkt;
	int len;
	int freeType;
};

#endif // OVPAVFRAMESMARTPOINTER_H
