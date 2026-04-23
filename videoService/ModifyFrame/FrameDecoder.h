#pragma once

#include "../VpDataSmartPointer.h"
#include "../StreamInput.h"
#include "./RawBitmapOutput.h"
#include "./BitmapHandlerGenerator.h"
#include <vector>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

#ifdef PLATFORM_WINDOWS

#include "ffmpeg_dxva2.h"

#endif

#include <list>
#include <thread>
#include <mutex>

class DecodeItem
{
public:
	DecodeItem()
	{
		frameType = VpFrameTypeNone;
		pts = dts = 0;
		timeStamp = 0;
		data = nullptr;
	}

	VpFrameType frameType;
	long long pts;
	long long dts;
	long long timeStamp;
	VpDataSmartPointer* data;
};

enum DecodeStateType
{
	DecodeStateTypeNormal			=	0,
	DecodeStateTypeFormerNeedDecode =	1,
};

class HandlerDecodeItem
{
public:
	VpFrameType frameType;
	VpBmpType bmpType;
	long long pts;
	long long dts;
	long long timestamp;
	VpDataSmartPointer* pointer;
};

class FrameDecoder;

enum ThreadBmpState
{
	ThreadBmpStateNone,
	ThreadBmpStateInactive,
	ThreadBmpStateActive,
	ThreadBmpStateActiveClearBuffer,
};

class HandlerDecodeState
{
public:
	VpRawBitmapHandler* handler;
	enum DecodeStateType state;
	std::thread* thread;
	enum ThreadBmpState active;	// to control whether to stop the thread.
	std::list<HandlerDecodeItem> data;
	FrameDecoder* decoder;
    int videoFps;
	
	int getTotalFrameDepositeStatistic();	
	int inputFrameDepositeStatistic;
	int bmpHandlerFrameDepositeStatistic;
	int currentBufferCount; // for the logic of releasing all buffer .
	
};

enum DecodeHardwareOption
{
	DecodeHardwareOptionAlwaysSoftware		= 0,		// always use software decode, the hardware decode is not allowed, this is the default value.
	DecodeHardwareOptionAllowHardware		= 1,		// try hardware decode with ffmpeg, it will switch to software decode if the hardware decode fail.
	DecodeHardwareOptionAllowHardwareDxva2	= 2,		// try hardware decode with dxva2, it will switch to software decode if the hardware decode fail.
};


// frame decoder
class FrameDecoder
{
public:
	FrameDecoder();
	
	~FrameDecoder();
	
	//	params	:	decodeUseHardware	-	is set by the SDK users
	int initParam(VpMediaType type, unsigned long long id, void* userData, int width, int height, VpMediaTimebase timeBase, int fps, DecodeHardwareOption decodeHardwareOption, AVCodecContext* codeContext, unsigned long long hwndWin);

	void delOneInput();

	void setStreamId(unsigned long long id, void* userData);

	void setDecodeType(VpMediaType type);
	
	bool isAlive();

	void setAlive(bool alive);

	int decode(DecodeItem& item);

	void setBmpHandlerGenerator(VpBitmapHandlerGenerator* handlerGenerator);

	int getDepositeQueueSize(); // it returns a maxium queue size of three handlers . 

private:
	int initFfmpegDecoder(DecodeHardwareOption decodeHardwareOption, AVCodecContext* codecContext);

	void addOneHandler(unsigned long long id, VpRawBitmapHandler* handle, int fps);	

	static int getAVFrameBufferSize(enum AVPixelFormat dstFmt, int width, int height);

	static int convertYuvToBgr(unsigned long long streamId, AVFrame* src, enum AVPixelFormat dstFmt, int debugStreamId, AVFrame** dst);
    
#ifdef PLATFORM_WINDOWS
	// nv12 surface to nv12 avframe
	static int copyNv12SurfaceToMem(unsigned long long streamId, IDirect3DSurface9* surface, int width, int height, int debugStreamId, AVFrame** dst);
#endif

	static int convertSurfaceToAvframeaa(AVFrame* src, AVFrame** dst);

	bool putToBmpHandler(AVFrame* decodeFrame, VpFrameType frameType, long long pts, long long dts, long long timestamp, std::vector<bool>& needNow, std::vector<HandlerDecodeState>& handlers);

	void putReconnectToBmpHandler(DecodeItem& reconnect);

	static enum AVPixelFormat convertMediaType(enum VpBmpType type);

	static void threadBmpHandler(void* param);
  
#ifdef PLATFORM_WINDOWS

	static int initDxva2(AVCodecContext *codecctx, AVCodec *codec, IDirect3D9* d3d, IDirect3DDevice9* dev, unsigned long long hwnd);

#endif

	void releaseDecoder();

	void releaseAllBuffer();

private:
	unsigned long long streamId;
	void* userParamData; 
	bool alive;
	VpMediaType decodeType;
	std::vector<HandlerDecodeState> bitmapHandlers;
	VpRawBitmapHandler* mostFreq; // useless
	std::mutex lockCommon;	// one lock for all bitmap handlers, it's enough because there will be a few of handlers.

private:
	AVCodecContext*	avcodecContext;	
	AVCodec* avcodecCode;		
	AVFrame* avframeDecode;
	bool continueDecode;

private:
	int videoWidth;
	int videoHeight;
	VpMediaTimebase videoTimeBase;
	unsigned long long hwnd;

	DecodeHardwareOption lastDecodeHardwareOption;	// just for re-opening . 
	AVCodecContext* lastCodecContext;				// just for re-opening, could be null.

private:
	unsigned int stTotalDecodeConsume;
	unsigned int stTotalDecodeFrame;
	unsigned int stTotalConvertYuvConsume;
	unsigned int stTotalConvertYuvFrame;

private:
	VpBitmapHandlerGenerator* bmpHandlerGenerator;
};

