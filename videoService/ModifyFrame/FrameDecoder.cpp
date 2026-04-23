#include "glog/logging.h" 
#include "./FrameDecoder.h"
#include "../StreamInput/OVpAvframeSmartPointer.h"
#include "./Common/Utility.h"
#include "./DxDeviceMan.h"
#include <assert.h>
#include <limits.h>
#include <map>
#include <list>

extern "C"
{
#include <libavutil/imgutils.h>
}

#pragma comment(lib,"avcodec.lib")
#pragma comment(lib,"avformat.lib")
#pragma comment(lib,"avdevice.lib")
#pragma comment(lib,"avutil.lib")
#pragma comment(lib,"avfilter.lib")
#pragma comment(lib,"swscale.lib")

FrameDecoder::FrameDecoder()
{
	alive = false;
	streamId = 0;
	userParamData = nullptr;
	videoTimeBase.den = videoTimeBase.num = 0;
	decodeType = VpMediaTypeNone;
	mostFreq = NULL;
	avcodecContext = NULL;
	avcodecCode = NULL;
	avframeDecode = NULL;
	continueDecode = true;
	bmpHandlerGenerator = NULL;

	videoWidth = videoHeight = 0;
	stTotalDecodeConsume = stTotalDecodeFrame = 0;
	stTotalConvertYuvConsume = stTotalConvertYuvFrame = 0;

	lastDecodeHardwareOption = DecodeHardwareOptionAlwaysSoftware;
	lastCodecContext = nullptr;
}

FrameDecoder::~FrameDecoder()
{
	delOneInput();
}

void FrameDecoder::delOneInput()
{
	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		i->active = ThreadBmpStateInactive;
	}
	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		if (i->thread != nullptr)
		{
            i->thread->join();
            delete i->thread;
			i->thread = NULL;
		}
	}
	
	DxDeviceMan* deviceMan = DxDeviceMan::makeInstance();

	deviceMan->recreateDevice(streamId); // to tell the both decoder and surface of dxva2 not to be used again . 
	releaseDecoder();	

	LOG(INFO) << "prepare to releaseDevice " << streamId << " " << hwnd;
	deviceMan->releaseDevice(streamId);
	LOG(INFO) << "end releaseDevice " << streamId << " " << hwnd;
	/// av_free_packet(&avpacketH264); // suchuhui note : has read the code of ffmpeg, there is no such need . 

	if (lastCodecContext)
	{
		av_free(lastCodecContext);
		lastCodecContext = NULL;
	}

	if (NULL != avframeDecode)
	{
		av_frame_free(&avframeDecode);
		avframeDecode = NULL;
	}

    lockCommon.lock();
	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		for (std::list<HandlerDecodeItem>::iterator j = i->data.begin(); j != i->data.end(); ++j)
		{
			if (j->pointer)
			{
				LOG(INFO) << " delOneInput defer " << (unsigned long long)j->pointer;
				j->pointer->defer();
			}
		}
	}
	bitmapHandlers.clear();
    lockCommon.unlock();
}

void FrameDecoder::releaseDecoder()
{
	if (NULL != avcodecContext)
	{
		DxDeviceMan* deviceMan = DxDeviceMan::makeInstance();

		LOG(INFO) << "ok lockOneDevice " << streamId << " " << hwnd;
		int lockRes = deviceMan->lockOneDevice(streamId, true);
		LOG(INFO) << "ok lockOneDevice " << streamId << " " << hwnd;

		if (lockRes != -1)
		{
			avcodec_close(avcodecContext);			

#ifdef PLATFORM_WINDOWS
			dxva2_uninit(avcodecContext);
#endif
			av_free(avcodecContext);
			avcodecContext = NULL;
			avcodecCode = NULL;

			deviceMan->unlockOneDevice(streamId);
		}
	}

}

void FrameDecoder::addOneHandler(unsigned long long id, VpRawBitmapHandler* handle, int fps)
{
	if (handle)
	{
		if (handle->init() == 0)
		{
			HandlerDecodeState state;
			state.handler = handle;
			state.state = DecodeStateTypeNormal;
            state.thread = nullptr;
			state.active = ThreadBmpStateActive;
			state.decoder = this;
            state.videoFps = fps;
			state.bmpHandlerFrameDepositeStatistic = 0;
			state.inputFrameDepositeStatistic = 0;
			state.currentBufferCount = 0;
			bitmapHandlers.push_back(state);
		}
		else
		{
			LOG(ERROR) << "VpRawBitmapHandler::init failed";
		}
	}
	else
	{
		LOG(ERROR) << " NULL handle";
	}
}

void FrameDecoder::setBmpHandlerGenerator(VpBitmapHandlerGenerator* handlerGenerator)
{
	bmpHandlerGenerator = handlerGenerator;
}

//	params	:	decodeUseHardware	-	is set by the SDK users
int FrameDecoder::initParam(VpMediaType type, unsigned long long id, void* userData, int width, int height, VpMediaTimebase timeBase, int fps, DecodeHardwareOption decodeHardwareOption, AVCodecContext* codeContext, unsigned long long hwndWin)
{
	LOG(INFO) << "FrameDecoder::initParam " << id << " DecodeHardwareOption " << decodeHardwareOption;
#ifdef PLATFORM_WINDOWS
#else
	if (decodeHardwareOption == DecodeHardwareOptionAllowHardwareDxva2)
	{
		decodeHardwareOption = DecodeHardwareOptionAlwaysSoftware;
		LOG(WARNING) << "DecodeHardwareOptionAllowHardwareDxva2 doesn't support in non-windows system , use DecodeHardwareOptionAlwaysSoftware instead ";
	}
#endif

	videoWidth = width;
	videoHeight = height;
	videoTimeBase = timeBase;
	hwnd = hwndWin;
	lastDecodeHardwareOption = decodeHardwareOption;
	setDecodeType(type);
	setStreamId(id, userData);

	if (codeContext)
	{
		lastCodecContext = avcodec_alloc_context3(avcodecCode);
		if (NULL == lastCodecContext)
		{
			return -1;
		}
		avcodec_copy_context(lastCodecContext, codeContext);
	}

	if (bmpHandlerGenerator)
	{
		std::vector<VpRawBitmapHandler*> vec = bmpHandlerGenerator->makeHandler();
		for (std::vector<VpRawBitmapHandler*>::iterator i = vec.begin(); i != vec.end(); ++i)
		{
			addOneHandler(id, *i, fps);
		}
	}

	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
        i->thread = new std::thread(FrameDecoder::threadBmpHandler, (void*)(&(*i)));
		if (i->thread == nullptr)
		{
			return -1;
		}
	}

	if (initFfmpegDecoder(lastDecodeHardwareOption, lastCodecContext) != 0)
		return -1;

	return 0;
}

#ifdef PLATFORM_WINDOWS

int FrameDecoder::initDxva2(AVCodecContext *codecctx, AVCodec *codec, IDirect3D9* d3d, IDirect3DDevice9* dev, unsigned long long hwnd)
{
	codecctx->thread_count = 1;  // Multithreading is apparently not compatible with hardware decoding
	InputStream *ist = new InputStream();
	ist->hwaccel_id = HWACCEL_AUTO;
	ist->active_hwaccel_id = HWACCEL_AUTO;
	ist->hwaccel_device = nullptr;
	ist->dec = codec;
	ist->dec_ctx = codecctx;

	codecctx->opaque = ist;
	if (dxva2_init(codecctx, (HWND)hwnd, d3d, dev) == 0) // suchuhui note : need to pass an available hwnd to it ?
	{
		codecctx->get_buffer2 = ist->hwaccel_get_buffer;
		codecctx->get_format = GetHwFormat;
		codecctx->thread_safe_callbacks = 1;	// 0; // thread_safe_callbacks is set to 1 in the original code 

		return 0;
	}
	else
	{
		LOG(ERROR) << "dxva2_init failed ";
		dxva2_uninit(codecctx);
		return -1;
	}
}

#endif

int FrameDecoder::initFfmpegDecoder(DecodeHardwareOption decodeHardwareOption, AVCodecContext* codecContext)
{
	if (avcodecCode == NULL)
	{
		AVCodecID codeId = (codecContext ? codecContext->codec_id : convertCodecType(decodeType));
		if (codeId == AV_CODEC_ID_NONE)
		{
            LOG(ERROR) << "unknown codec . streamId " << streamId << " codec " << codeId;
			return -1;
		}

		bool enableHardDecode = (decodeHardwareOption == DecodeHardwareOptionAllowHardware);
		if (enableHardDecode && codeId == AV_CODEC_ID_H264)
		{
			// 查找H264的硬解码器
			avcodecCode = avcodec_find_decoder_by_name("h264_cuvid");
			if (avcodecCode)
			{
				LOG(INFO) << "finding hardware decode is successful " << streamId << " h264_cuvid ";
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h264_qsv"); // intel收费
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h264_qsv ";
				}
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h264_vaapi"); // intel免费
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h264_vaapi ";
				}
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h264_mediacodec"); // Android提供的用于访问低层多媒体编/解码器接口			
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h264_mediacodec ";
				}
			}
		}
		else if (enableHardDecode && codeId == AV_CODEC_ID_H265)
		{
			// 查找H265的硬解码器
			avcodecCode = avcodec_find_decoder_by_name("h265_cuvid");
			if (avcodecCode)
			{
				LOG(INFO) << "finding hardware decode is successful " << streamId << " h265_cuvid ";
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h265_qsv");
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h265_qsv ";
				}
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h265_vaapi");
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h265_vaapi ";
				}
			}
			if (!avcodecCode)
			{
				avcodecCode = avcodec_find_decoder_by_name("h265_mediacodec");
				if (avcodecCode)
				{
					LOG(INFO) << "finding hardware decode is successful " << streamId << " h265_mediacodec ";
				}
			}
		}
		if (!avcodecCode)
		{
			avcodecCode = avcodec_find_decoder(codeId);
			if (avcodecCode)
			{
				LOG(INFO) << "finding software decode is successful " << streamId << " codeId " << codeId;
			}
			else
			{
				LOG(ERROR) << "finding software decode is failed " << streamId << " codeId " << codeId;
				google::FlushLogFiles(google::GLOG_INFO);
			}
		}
	}
	if (!avcodecCode)
	{
		///assert(0);
		return -1;
	}

	avcodecContext = avcodec_alloc_context3(avcodecCode);
	if (NULL == avcodecContext)
	{
		avcodecCode = NULL;
		assert(0);
		return -1;
	}
	avcodecContext->opaque = nullptr;

	LOG(INFO) << "initFfmpegDecoder" << streamId;

	if (codecContext)
		avcodec_copy_context(avcodecContext, codecContext);

	LOG(INFO) << "initFfmpegDecoder " << streamId;

	DX_DEVICE_MAN_TYPE dxDeviceType = DX_DEVICE_MAN_TYPE_COMMON;
	if (decodeHardwareOption == DecodeHardwareOptionAllowHardwareDxva2)
		dxDeviceType = DX_DEVICE_MAN_TYPE_LOCK_RECREATE_DIRECTX;

	DxDeviceMan* dxMan = DxDeviceMan::makeInstance();

#ifdef PLATFORM_WINDOWS
	IDirect3D9* d3d = nullptr;
	IDirect3DDevice9* dev = nullptr;
	if (dxMan->makeDevice(dxDeviceType, streamId, (HWND)hwnd, 0, 0, &d3d, &dev) != 0)
	{
		LOG(ERROR) << "dxMan->makeDevice failed " << streamId << " " << hwnd;

		av_free(avcodecContext);
		avcodecContext = NULL;
		avcodecCode = NULL;

		return -1;
	}
	LOG(INFO) << "initFfmpegDecoder " << streamId;

	if (decodeHardwareOption == DecodeHardwareOptionAllowHardwareDxva2)
	{
		LOG(INFO) << "initFfmpegDecoder " << streamId;

		if (initDxva2(avcodecContext, avcodecCode, d3d, dev, hwnd))
		{
			LOG(WARNING) << "initDxva2 failed, use software decode instead." << streamId << " " << hwnd;

			dxva2_uninit(avcodecContext);
			av_free(avcodecContext);
			avcodecContext = NULL;
			avcodecCode = NULL;

			dxMan->releaseDevice(streamId);

			return -1;
		}
		else
			LOG(INFO) << "initDxva2 successful. " << streamId << " " << hwnd;

		LOG(INFO) << "initFfmpegDecoder " << streamId;
	}

#else
	if (dxMan->makeDevice(dxDeviceType, streamId) != 0)
	{
		LOG(ERROR) << "dxMan->makeDevice failed " << streamId << " ";

		av_free(avcodecContext);
		avcodecContext = NULL;
		avcodecCode = NULL;

		return -1;
	}
#endif	

	LOG(INFO) << "initFfmpegDecoder " << streamId;

	if (avcodec_open2(avcodecContext, avcodecCode, 0) != 0)
	{
		assert(0);      
#ifdef PLATFORM_WINDOWS
		dxva2_uninit(avcodecContext);
#endif
		av_free(avcodecContext);
		avcodecContext = NULL;
		avcodecCode = NULL;

		dxMan->releaseDevice(streamId);

		return -1;
	}

	LOG(INFO) << "initFfmpegDecoder " << streamId;

	return 0;
}

bool FrameDecoder::isAlive()
{
	return alive;
}

void FrameDecoder::setAlive(bool alive)
{
	this->alive = alive;
}

enum AVPixelFormat FrameDecoder::convertMediaType(enum VpBmpType type)
{
	enum AVPixelFormat ret = AV_PIX_FMT_NONE;
	switch (type)
	{
	case VpBmpTypeBgr24:
		ret = AV_PIX_FMT_BGR24;
		break;
	case VpBmpTypeYuv420:
		ret = AV_PIX_FMT_YUV420P;
		break;
	case VpBmpTypeDxva2Nv12:
		ret = AV_PIX_FMT_DXVA2_VLD;
		break;
	default:
		ret = AV_PIX_FMT_NONE;
	}

	return ret;
}

class NeedToProcessBmpItem
{
public:
	HandlerDecodeState* handler;
	VpDataSmartPointer* pointer;
	VpBmpType bmpType;
};

// make BGR24 share bitmap and put to the analyse threads
bool FrameDecoder::putToBmpHandler(AVFrame* decodeFrame, VpFrameType frameType, long long pts, long long dts, long long timestamp, std::vector<bool>& needNow, std::vector<HandlerDecodeState>& handlers)
{
	std::map<VpBmpType, VpDataSmartPointer*> pointers;
	std::list<NeedToProcessBmpItem> smPointers;
	bool needFreeFrame = true;

	// VpBmpType
	for (int i = 0; i != needNow.size(); ++i)
	{
		VpDataSmartPointer* han = NULL;
		VpBmpType bmpType = handlers[i].handler->getBitmapType(streamId);

		if (needNow[i] == true || handlers[i].state == DecodeStateTypeFormerNeedDecode)
		{
			std::map<VpBmpType, VpDataSmartPointer*>::iterator foundPointer = pointers.find(bmpType);
			if (foundPointer != pointers.end())
			{
				han = foundPointer->second;
				han->refer();
			}
			else
			{
				enum AVPixelFormat pixType = convertMediaType(bmpType);
				if (pixType != AV_PIX_FMT_NONE)
				{
					if (decodeFrame->format == pixType) // could be AV_PIX_FMT_YUV420P
					{
						OVpAvframeSmartPointer* pt = new OVpAvframeSmartPointer;
						if (pt)
						{
							// av_frame_move_ref(frame, decodeFrame);
							needFreeFrame = false;
							pt->setPacket(decodeFrame, 0, 0);
							pointers[bmpType] = pt;
							han = pt;
						}
					}
					else
					{
						int len = getAVFrameBufferSize(convertMediaType(bmpType), decodeFrame->width, decodeFrame->height);
						OVpAvframeSmartPointer* pt = new OVpAvframeSmartPointer;
						if (pt)
						{
							auto startTime = gettimeofday();

							AVFrame* dst = NULL;
							if (convertYuvToBgr(streamId, decodeFrame, pixType, streamId, &dst) == 0)
							{
								pt->setPacket(dst, len, 1);
								pointers[bmpType] = pt;
								han = pt;

								startTime = gettimeofday() - startTime;
								stTotalConvertYuvConsume += startTime;
								++stTotalConvertYuvFrame;

								if (stTotalConvertYuvFrame > 100)
								{
									LOG(INFO) << "average convert yuv " << streamId << " consume . " << " " << stTotalConvertYuvConsume / stTotalConvertYuvFrame << " ms per frame " << "(" << stTotalConvertYuvConsume << "/" << stTotalConvertYuvFrame << ")";
									stTotalConvertYuvConsume = 0;
									stTotalConvertYuvFrame = 0;
								}
							}
							else
							{
								LOG(ERROR) << "convertYuvToBgr failed " << streamId << " " << hwnd;
								pt->defer();
							}


						}
						else
						{
							assert(false);
						}
					}
				}
				else
				{
					LOG(WARNING) << " pixel format is NONE " << streamId; // it could happen in rare occasion . 
				}
			}
		}

		if (han != NULL)
		{
			NeedToProcessBmpItem item;
			item.handler = &handlers[i];
			item.pointer = han;
			item.bmpType = bmpType;
			smPointers.push_back(item);
		}

	}

    lockCommon.lock();
	for (std::list<NeedToProcessBmpItem>::iterator i = smPointers.begin(); i != smPointers.end(); ++i)
	{
		HandlerDecodeItem item;
		item.pointer = i->pointer;
		item.frameType = frameType;
		item.bmpType = i->bmpType;
		item.pts = pts;
		item.dts = dts;
		item.timestamp = timestamp;
		i->handler->data.push_back(item);
		i->handler->inputFrameDepositeStatistic = i->handler->data.size();
	}
    lockCommon.unlock();

	return needFreeFrame;
}

void FrameDecoder::putReconnectToBmpHandler(DecodeItem& reconnect)
{
	assert(reconnect.frameType == VpFrameTypeReconnect);
	HandlerDecodeItem item;
	item.pointer = nullptr;
	item.frameType = reconnect.frameType;
	item.bmpType = VpBmpTypeReconnect;
	item.pts = reconnect.pts;
	item.dts = reconnect.dts;
	item.timestamp = reconnect.timeStamp;

    lockCommon.lock();
	for (auto i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		i->data.push_back(item);
		i->inputFrameDepositeStatistic = i->data.size();
	}
    lockCommon.unlock();
}

void FrameDecoder::releaseAllBuffer()
{
	LOG(INFO) << "releaseAllBuffer " << streamId << " " << hwnd;

	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		i->active = ThreadBmpStateActiveClearBuffer;
        lockCommon.lock();

		for (std::list<HandlerDecodeItem>::iterator j = i->data.begin(); j != i->data.end(); ++j)
		{
			if (j->pointer)
				j->pointer->defer();

		}
		i->data.clear();

        lockCommon.unlock();
	}

	LOG(INFO) << "releaseAllBuffer " << streamId << " " << hwnd;

	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		for (;;)
		{
			if (i->currentBufferCount == 0)
			{
				i->active = ThreadBmpStateActive;
				break;
			}
			else
			{
				int debug = i->currentBufferCount;
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
		}
	}

	LOG(INFO) << "releaseAllBuffer " << streamId << " " << hwnd;

	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		if (i->handler)
		{
			i->handler->releaseAllBuffer(streamId);
		}
	}
}

// decide when to decode frames.
int FrameDecoder::decode(DecodeItem& item)
{
	if (item.frameType == VpFrameTypeReconnect)
	{
		LOG(INFO) << "reconnect " << streamId;
		putReconnectToBmpHandler(item);
		return getDepositeQueueSize();
	}
	if (avcodecCode == NULL || avcodecContext == NULL)
	{
		// only the dxva2 hardware decode will step into this flow, the software decode and ffmpeg hardware decode will not step into this . 
		LOG(WARNING) << "avcodecContext is null , ready to recreate it " << streamId << " " << hwnd;

		///Sleep(1000);
		if (initFfmpegDecoder(lastDecodeHardwareOption, lastCodecContext) == 0)
		{
			LOG(INFO) << "initFfmpegDecoder success " << streamId << " " << hwnd;
		}
		else
		{
			LOG(ERROR) << "initFfmpegDecoder failed " << streamId << " " << hwnd;
			return -1;
		}
	}

	std::vector<bool> lsNeed;

	bool needDecode = false;
	bool formerNeedDecode = false;
	for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		if (i->handler->getRoughFreq(streamId) == 0) // high frequency means that it needs to decode very frames.
			needDecode = true;
		if (i->handler->needFrame(streamId, userParamData, item.frameType, videoTimeBase, item.pts, item.dts))
		{
			needDecode = true;
			lsNeed.push_back(true);
		}
		else
		{
			lsNeed.push_back(false);
		}

		if (i->state == DecodeStateTypeFormerNeedDecode)
		{
			formerNeedDecode = true;
		}
	}

	if (item.frameType == VpFrameTypeIFrame)
	{
		continueDecode = true;
		LOG(INFO) << " prepare to decode iframe, streamId " << streamId;
	}

	AVPacket avpacketH264;
	av_init_packet(&avpacketH264);

	if (continueDecode)
	{
		if (needDecode || formerNeedDecode)
		{
			int decoded = 0;
			avpacketH264.data = (uint8_t*)item.data->getData();
			avpacketH264.size = item.data->getDataLen();
			avpacketH264.dts = item.dts;
			avpacketH264.pts = item.pts;

			auto decodeTime = gettimeofday();

			avframeDecode = av_frame_alloc(); // suchuhui note : this function doesn't not exist now , avcodec_alloc_frame();
			if (avframeDecode)
			{
				avcodecContext->refcounted_frames = 1;

				DxDeviceMan* deviceMan = DxDeviceMan::makeInstance();

				int lockRes = deviceMan->lockOneDevice(streamId, false);
				if (lockRes == 1)
				{
					LOG(INFO) << "ok lockOneDevice " << streamId << " " << hwnd;

					releaseAllBuffer();

					LOG(INFO) << "ok lockOneDevice " << streamId << " " << hwnd;

					releaseDecoder(); // recreate the device in the next round in the beginning of FrameDecoder::decode(DecodeItem& item) by invoking initFfmpegDecoder. 

					LOG(INFO) << "prepare to releaseDevice " << streamId << " " << hwnd;
					deviceMan->releaseDevice(streamId);
					LOG(INFO) << "end releaseDevice " << streamId << " " << hwnd;
				}

				if (lockRes == 0)
				{
					avcodec_decode_video2(avcodecContext, avframeDecode, &decoded, &avpacketH264);
					deviceMan->unlockOneDevice(streamId);
				}
				else
				{
					LOG(ERROR) << "lockOneDevice failed . " << streamId << " hwnd " << hwnd << " " << lockRes;
				}

				if (0 != decoded)
				{
					if (putToBmpHandler(avframeDecode, item.frameType, item.pts, item.dts, item.timeStamp, lsNeed, bitmapHandlers))
					{
						av_frame_unref(avframeDecode);
						av_frame_free(&avframeDecode);
						avframeDecode = NULL;
					}
					else
					{
						avframeDecode = NULL;
					}
					for (std::vector<HandlerDecodeState>::iterator i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
					{
						i->state = DecodeStateTypeNormal;
					}
				}
				else
				{
					av_frame_free(&avframeDecode);
				}
			}

			decodeTime = gettimeofday() - decodeTime;
			stTotalDecodeConsume += decodeTime;
			++stTotalDecodeFrame;

			if (stTotalDecodeFrame > 100)
			{
				LOG(INFO) << "average decode " << streamId << " consume . " << " " << stTotalDecodeConsume / stTotalDecodeFrame << " ms per frame " << "(" << stTotalDecodeConsume << "/" << stTotalDecodeFrame << ")";
				stTotalDecodeConsume = 0;
				stTotalDecodeFrame = 0;
			}
		}
		else
		{
			continueDecode = false;
		}
	}
	else
	{
		if (needDecode)
		{
			for (int i = 0; i != lsNeed.size(); ++i)
			{
				if (lsNeed[i] == true)
				{
					bitmapHandlers[i].state = DecodeStateTypeFormerNeedDecode;
				}
			}
		}
	}

	return getDepositeQueueSize();
}

int FrameDecoder::getDepositeQueueSize() // it returns a maxium queue size of three handlers . 
{
	int ret = 0;

    lockCommon.lock();

	for (auto i = bitmapHandlers.begin(); i != bitmapHandlers.end(); ++i)
	{
		int one = i->getTotalFrameDepositeStatistic();
		if (one > ret)
		{
			ret = one;
		}
	}

    lockCommon.unlock();

	return ret;
}

void FrameDecoder::setDecodeType(VpMediaType type)
{
	assert(type == VpMediaTypeH264 || type == VpMediaTypeH265);
	decodeType = type;
}

void FrameDecoder::setStreamId(unsigned long long id, void* userData)
{
	streamId = id;
	userParamData = userData;
}

int FrameDecoder::getAVFrameBufferSize(enum AVPixelFormat dstFmt, int width, int height)
{
	return avpicture_get_size(dstFmt, width, height);
}

int FrameDecoder::convertYuvToBgr(unsigned long long streamId, AVFrame* src, enum AVPixelFormat dstFmt, int debugStreamId, AVFrame** dst) // dstFmt AV_PIX_FMT_BGR24
{
	if (dst == NULL)
		return -1;
	*dst = NULL;

	AVFrame* srcConvert = nullptr;
	if ((enum AVPixelFormat)src->format == AV_PIX_FMT_DXVA2_VLD)
	{        
#ifdef PLATFORM_WINDOWS
		if (copyNv12SurfaceToMem(streamId, (IDirect3DSurface9*)src->data[3], src->width, src->height, debugStreamId, &srcConvert))
		{
			LOG(ERROR) << "copyNv12SurfaceToMem failed " << debugStreamId << " " << dstFmt;
			return -1;
		}
#else
        LOG(ERROR) << "AV_PIX_FMT_DXVA2_VLD doesn't support in linux ";
        return -1;
#endif
	}
	else
		srcConvert = src;

	AVFrame	*frameBgr;
	frameBgr = av_frame_alloc(); //  suchuhui note : this function doesn't not exist now ,  avcodec_alloc_frame();	// suchuhui , frequently alloc and free , shoud optimize.
	if (frameBgr == NULL)
		return -1;

	if (avpicture_alloc((AVPicture *)frameBgr, dstFmt, srcConvert->width, srcConvert->height) < 0)
	{
		av_frame_free(&frameBgr);

		if (src != srcConvert)
		{
			if (srcConvert->data && srcConvert->data[0])
			{
				av_free(srcConvert->data[0]);
			}
			av_frame_free(&srcConvert);
		}
		LOG(ERROR) << "avpicture_alloc failed " << debugStreamId << " " << dstFmt;
		return -1;
	}

	SwsContext*	img_convert_ctx = sws_getContext(srcConvert->width, srcConvert->height, (enum AVPixelFormat)srcConvert->format, srcConvert->width, srcConvert->height, dstFmt, SWS_BICUBIC, NULL, NULL, NULL);
	sws_scale(img_convert_ctx, (const uint8_t* const*)srcConvert->data, srcConvert->linesize, 0, srcConvert->height, frameBgr->data, frameBgr->linesize);  // suchuhui , frequently alloc and free , shoud optimize.
	// libyuv::NV12ToI420 could be faster than sws_scale, because it uses neon instruction ? 

	sws_freeContext(img_convert_ctx);  // suchuhui , frequently alloc and free , shoud optimize.
									   //av_frame_unref(frameBgr);

	if (src != srcConvert)
	{
		if (srcConvert->data && srcConvert->data[0])
		{
			av_free(srcConvert->data[0]);
		}
		av_frame_free(&srcConvert);
	}

	*dst = frameBgr;
	return 0;
}

#ifdef PLATFORM_WINDOWS

int FrameDecoder::copyNv12SurfaceToMem(unsigned long long streamId, IDirect3DSurface9* surface, int width, int height, int debugStreamId, AVFrame** dst)
{
	if (surface == nullptr || width == 0 || height == 0)
		return -1;
	if (dst == nullptr)
		return -1;
	*dst = nullptr;

	AVFrame	*frameBgr;
	frameBgr = av_frame_alloc();
	if (frameBgr == nullptr)
		return -1;

	enum AVPixelFormat format = AV_PIX_FMT_NV12;

	if (avpicture_alloc((AVPicture *)frameBgr, format, width, height) < 0) // av_frame_get_buffer doesn't function well.
	{
		av_frame_free(&frameBgr);
		return -1;
	}

	DxDeviceMan* deviceMan = DxDeviceMan::makeInstance();
	int lockRes = deviceMan->lockOneDevice(streamId, false);
	if (lockRes != 0)
	{
		LOG(ERROR) << "copyNv12SurfaceToMem, lockOneDevice failed " << streamId;

		if (frameBgr->data && frameBgr->data[0])
		{
			av_free(frameBgr->data[0]);
		}
		av_frame_free(&frameBgr);

		return -1;
	}

	D3DLOCKED_RECT d3d_rect;
	HRESULT lRet = surface->LockRect(&d3d_rect, nullptr, D3DLOCK_DONOTWAIT | D3DLOCK_READONLY);
	if (FAILED(lRet))
	{
		LOG(WARNING) << "surfacee->LockRect failed " << debugStreamId;

		deviceMan->unlockOneDevice(streamId);

		if (frameBgr->data && frameBgr->data[0])
		{
			av_free(frameBgr->data[0]);
		}
		av_frame_free(&frameBgr);

		return -1;
	}

	uint8_t* surfaceData = (uint8_t*)d3d_rect.pBits;
	int surfaceStride = d3d_rect.Pitch;

	uint8_t* data[8];
	long long linesize[8];
	memset(data, 0, sizeof(data));
	memset(linesize, 0, sizeof(linesize));

	data[0] = surfaceData;
	linesize[0] = surfaceStride;

	data[1] = surfaceData + surfaceStride * height;
	linesize[1] = surfaceStride; // nv12 is 'u + v combination'. 

	/*
	// use software convert .
	for (int i = 0; i < height; i++)
		memcpy(frameBgr->data[0] + i * frameBgr->linesize[0], data[0] + i * linesize[0], linesize[0]);
	// U and V
	for (int i = 0; i < height / 2; i++)
		memcpy(frameBgr->data[1] + i * frameBgr->linesize[1], data[1] + i * linesize[1], linesize[1]);
	*/

	long long dstLinesize[8];
	for (int i = 0; i < sizeof(frameBgr->linesize) / sizeof(frameBgr->linesize[0]); ++i)
	{
		dstLinesize[i] = frameBgr->linesize[i];
	}
	av_image_copy_uc_from(frameBgr->data, dstLinesize, (const uint8_t**)data, linesize, AV_PIX_FMT_NV12, width, height);

	frameBgr->format = format;
	frameBgr->width = width;
	frameBgr->height = height;

	*dst = frameBgr;

	surface->UnlockRect();

	deviceMan->unlockOneDevice(streamId);

	return 0;
}

#endif

void FrameDecoder::threadBmpHandler(void* param)
{
	HandlerDecodeState* state = (HandlerDecodeState*)param;

	auto lastLog = gettimeofday();

	for (; state->active != ThreadBmpStateInactive;)
	{
		std::list<HandlerDecodeItem> data;
        state->decoder->lockCommon.lock();
		state->data.swap(data);
		state->bmpHandlerFrameDepositeStatistic += data.size();
		state->inputFrameDepositeStatistic = 0;
        state->decoder->lockCommon.unlock();

		state->currentBufferCount = data.size();
		auto now = gettimeofday();
		if (now - lastLog > 1000)
		{
			lastLog = now;
			LOG(INFO) << "currentBufferCount end " << state->decoder->streamId << " " << state->currentBufferCount << " " << state->decoder->hwnd;
		}

		if (data.size() > 0)
		{
			bool onlyIframe = false;
			static int drop = 0;
			if (data.size() > 60)
			{
				++drop;
				LOG(WARNING) << "packets deposited " << data.size() << " drop " << drop;
				onlyIframe = true;
			}

			bool statisticComputed = false;
			int stRemain = data.size();
			for (std::list<HandlerDecodeItem>::iterator i = data.begin(); i != data.end(); ++i)
			{
				if (state->active == ThreadBmpStateInactive || state->active == ThreadBmpStateActiveClearBuffer)
				{
					if (i->pointer)
						i->pointer->defer();
					continue;
				}

				if (onlyIframe && i->frameType == VpFrameTypeCommonFrame)
				{
					// suchuhui note : need to compute state->frameDepositeStatistic
					if (i->pointer)
						i->pointer->defer();
					stRemain--;
					continue;
				}

				if (i->frameType == VpFrameTypeIFrame)
				{
					LOG(INFO) << " prepare to put iframe to handler, streamId " << state->decoder->streamId << " pts " << i->pts;
				}

				char* bmpData = nullptr;
				int bmpDataLen = 0;
				int* bmpLineSize = nullptr;
				if (i->pointer)
				{
					bmpData = i->pointer->getData();
					bmpDataLen = i->pointer->getDataLen();
					bmpLineSize = i->pointer->getDataLinesize();
				}

                /*
                unsigned long long total = 0;
                for (int j = 0; j < i->pointer->getDataLen(); ++j)
                {
                    total += (i->pointer->getData())[j];
                }
                */

				int st = state->handler->onFrame(state->decoder->streamId, state->decoder->userParamData, i->bmpType, i->frameType, state->decoder->videoWidth, state->decoder->videoHeight, state->videoFps, state->decoder->videoTimeBase, i->pts, i->dts, i->timestamp, i->pointer); // suchuhui note : signal and signalLineSize is not implemented yet .
				if (i->pointer)
				{
					DxDeviceMan* deviceMan = DxDeviceMan::makeInstance();
					int lockRes = -1;		
					lockRes = deviceMan->lockOneDevice(state->decoder->streamId);					

					i->pointer->defer();

					if (lockRes == 0)
						deviceMan->unlockOneDevice(state->decoder->streamId);
				}

				stRemain--;
				state->bmpHandlerFrameDepositeStatistic = st + stRemain;
				statisticComputed = true;
			}

			if (statisticComputed == false)
			{
				state->bmpHandlerFrameDepositeStatistic = state->handler->onFrame(state->decoder->streamId, state->decoder->userParamData, VpBmpTypeTimer, VpFrameTypeNone, state->decoder->videoWidth, state->decoder->videoHeight, state->videoFps, state->decoder->videoTimeBase, 0, 0, 0, nullptr);
			}
		}
		else
		{
			state->bmpHandlerFrameDepositeStatistic = state->handler->onFrame(state->decoder->streamId, state->decoder->userParamData, VpBmpTypeTimer, VpFrameTypeNone, state->decoder->videoWidth, state->decoder->videoHeight, state->videoFps, state->decoder->videoTimeBase, 0, 0, 0, nullptr);
		}

        std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}

	LOG(INFO) << "exit threadBmpHandler " << state->decoder->streamId;
}

int HandlerDecodeState::getTotalFrameDepositeStatistic()
{
	return inputFrameDepositeStatistic + bmpHandlerFrameDepositeStatistic;
}