#include "glog/logging.h"
#include "./SegmentReencode.h"
#include "./PacketEncode.h"
#include "../TsMemHelper.h"
#include <thread>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

SegmentReencode::SegmentReencode()
{
}

SegmentReencode::~SegmentReencode()
{
}

class SR_REENCODE_THREAD_PARAM
{
public:
	SR_REENCODE_THREAD_PARAM()
	{
		_thread = nullptr;
		_decodeCodecContext = nullptr;
		_videoFps = _videoWidth = _videoHeight = 0;
	}
	std::thread *_thread;
	AVCodecContext *_decodeCodecContext;
	std::vector<AVPacket *> _framesInput;
	std::vector<AVPacket *> _framesOutput;
	int _videoFps;
	int _videoWidth;
	int _videoHeight;
	std::string _debugId;
};

static long long guessFps(AVRational avg, AVRational real);

static void reencodeThread(SR_REENCODE_THREAD_PARAM *param);

static int writeFramesToTsSegment(int width, int height, int timebaseDen, int timebaseNum, const std::vector<AVPacket *> &frames, std::string *resTsSegment);

static void releaseFfmpegContext(AVFormatContext *inputContext);

int SegmentReencode::reencode(const std::string& debugId, const std::string &segment, std::string *res)
{
	if (res == nullptr)
		return -1;
	res->clear();

	std::list<std::vector<AVPacket *>> frames;
	AVCodecContext *codecContext = nullptr;
	AVCodec *codec = nullptr;
	int fps = 0, width = 0, height = 0;
	int timebaseDen = 0, timebaseNum = 0;
	int ret = extractFramesFromSegment(debugId, segment, &frames, &codecContext, &codec, &fps, &width, &height, &timebaseDen, &timebaseNum);
	if (ret == -1)
		return -1;
	if (ret == 1)
	{
		LOG(INFO) << "not h265 no need to re-rencode ";
		*res = segment;
		if (codecContext)
		{
			av_free(codecContext);
		}
		return 0;
	}
	if (fps <= 0 || fps > 100)
	{
		LOG(WARNING) << "wrong fps " << debugId << " " << fps;
		fps = 25;
	}

	int tsCount = 0;
	std::vector<SR_REENCODE_THREAD_PARAM *> threads;
	for (auto i = frames.begin(); i != frames.end(); ++i)
	{
		SR_REENCODE_THREAD_PARAM *param = new SR_REENCODE_THREAD_PARAM;
		param->_videoFps = fps;
		param->_videoWidth = width;
		param->_videoHeight = height;
		param->_debugId = debugId;

		auto oneCodecContext = avcodec_alloc_context3(codec);
		oneCodecContext->opaque = nullptr;
		avcodec_copy_context(oneCodecContext, codecContext);
		if (avcodec_open2(oneCodecContext, codec, 0) != 0)
		{
			LOG(ERROR) << "vcodec_open2 failed " << oneCodecContext->codec_id << " " << debugId;
			delete param;
			avcodec_close(oneCodecContext);
			av_free(oneCodecContext);
			break;
		}
		param->_decodeCodecContext = oneCodecContext;

		param->_framesInput = *i;
		auto thread = new std::thread(reencodeThread, param);
		param->_thread = thread;

		threads.push_back(param);
		tsCount += i->size();
	}

	LOG(INFO) << "reencode, thread count " << frames.size() << " ts segment count " << tsCount << " " << debugId;

	std::vector<AVPacket *> allEncodeFrames;
	for (auto v : threads)
	{
		SR_REENCODE_THREAD_PARAM *param = v;
		param->_thread->join();
		if (param->_decodeCodecContext)
		{
			avcodec_close(param->_decodeCodecContext);
			av_free(param->_decodeCodecContext);
		}

		for (auto f : param->_framesOutput)
		{
			allEncodeFrames.push_back(f); // decode and encode ignore the b-frame issue, i will get wrong if the b-frames exist
		}

		delete param;
	}

	for (auto i = frames.begin(); i != frames.end(); ++i)
	{
		for (auto j = i->begin(); j != i->end(); ++j)
		{
			AVPacket *v = *j;
			av_packet_unref(v);
			av_free(v);
		}
	}

	// avcodec_close(avcodecContext);
	if (codecContext)
	{
		av_free(codecContext);
	}

	ret = writeFramesToTsSegment(width, height, timebaseDen, timebaseNum, allEncodeFrames, res);
	for (auto &i : allEncodeFrames)
	{
		AVPacket *v = i;
		av_packet_unref(v);
		av_free(v);
	}
	return ret;
}

int writeFramesToTsSegment(int width, int height, int timebaseDen, int timebaseNum, const std::vector<AVPacket *> &frames, std::string *resTsSegment)
{
	resTsSegment->clear();

	TsMemHelper tsHelper;
	if (tsHelper.begin(AV_CODEC_ID_H264, width, height, timebaseNum, timebaseDen, 10) != 0)
		return -1;

	for (auto v : frames)
	{
		tsHelper.writeVFrame(v);
	}
	tsHelper.end();

	if (tsHelper.getFileData())
		*resTsSegment = *(tsHelper.getFileData());

	return 0;
}

int guessBitrate(int img_width, int img_height, float frame_rate, int video_quality)
{
	return (uint32_t)(((img_width * img_height * 3 / 2) * video_quality / 10000.0f) * 8 * frame_rate);
}

void reencodeThread(SR_REENCODE_THREAD_PARAM *param)
{
	int bitrate = guessBitrate(param->_videoWidth, param->_videoHeight, param->_videoFps, 50);
	PacketEncode encoder;
	if (encoder.init(true, 0, param->_videoFps, bitrate, param->_videoWidth, param->_videoHeight, 2000, false) != 0)
	{
		LOG(ERROR) << "encoder.init failed . fps " << param->_videoFps << " width " << param->_videoWidth << " height" << param->_videoHeight << " " << param->_debugId;
		return;
	}

	for (auto v : param->_framesInput)
	{
		// avcodecContext->refcounted_frames = 1;
		int decoded = 0;
		auto avframeDecode = av_frame_alloc();
		int decres = avcodec_decode_video2(param->_decodeCodecContext, avframeDecode, &decoded, v);
		if (decres < 0)
		{
			LOG(ERROR) << "avcodec_decode_video2 failed . " << decres << " " << param->_debugId;
			av_frame_free(&avframeDecode);
		}
		else
		{
			if (0 != decoded)
			{
				AVPacket *encodePacket = av_packet_alloc();
				av_init_packet(encodePacket);
				encodePacket->data = NULL; // packet data will be allocated by the encoder
				encodePacket->size = 0;

				if (encoder.encode(avframeDecode, encodePacket) == 0)
				{
					param->_framesOutput.push_back(encodePacket);
				}
				else
				{
					LOG(ERROR) << "encoder.encode failed " << " " << param->_debugId;
					av_packet_free(&encodePacket);
				}

				av_frame_unref(avframeDecode);
				av_frame_free(&avframeDecode);
			}
			else
			{
				LOG(WARNING) << "avcodec_decode_video2 decoded is zero  " << " " << param->_debugId;
				av_frame_free(&avframeDecode);
			}
		}
	}
}

class SR_FFMPEG_READ_DATA_PARAM
{
public:
	SR_FFMPEG_READ_DATA_PARAM()
	{
		_data = nullptr;
		_offset = 0;
	}

	const std::string *_data;
	int _offset;
};

int SegmentReencode::extractFramesFromSegment(const std::string& debugId, const std::string &segment, std::list<std::vector<AVPacket *>> *frames, AVCodecContext **resCodecContext, AVCodec **resCodec, int *resFps, int *resWidth, int *resHeight, int *resTimebaseDen, int *resTimebaseNum)
{
	if (frames == nullptr || resCodecContext == nullptr || resCodec == nullptr || resFps == nullptr || resWidth == nullptr || resHeight == nullptr)
		return -1;
	frames->clear();
	*resCodecContext = nullptr;
	*resCodec = nullptr;
	*resTimebaseDen = 0;
	*resTimebaseNum = 0;

	SR_FFMPEG_READ_DATA_PARAM readParam;
	readParam._data = &segment;

	AVFormatContext *fmt_ctx = NULL;
	fmt_ctx = avformat_alloc_context();
	if (fmt_ctx == NULL)
	{
		LOG(ERROR) << "avformat_alloc_contex failed " << " " << debugId;
		return -1;
	}

	int buflen = 1024 * 128;
	unsigned char *iobuffer = (unsigned char *)av_malloc(buflen);
	AVIOContext *avio = avio_alloc_context(iobuffer, buflen, 0, &readParam, &(SegmentReencode::readDataCallback), NULL, NULL);
	fmt_ctx->pb = avio;
	AVInputFormat *piFmt = NULL;

	int ret = 0;
	ret = av_probe_input_buffer(avio, &piFmt, "", NULL, 0, segment.size()); // what if the segment is too small and the ffmpeg can't probe it ?
	if (ret != 0)
	{
		LOG(ERROR) << "av_probe_input_buffer error return" << ret << " " << debugId;
		releaseFfmpegContext(fmt_ctx);
		return -1;
	}

	ret = avformat_open_input(&fmt_ctx, "nothing", piFmt, nullptr);
	if (ret != 0)
	{
		char str[AV_ERROR_MAX_STRING_SIZE];
		memset(str, 0, sizeof(str));
		char *errstr = av_make_error_string(str, AV_ERROR_MAX_STRING_SIZE, ret);

		if (avio)
		{
			if (avio->buffer)
			{
				av_freep(&avio->buffer); // must free. suchuhui note .
				avio->buffer = NULL;
			}
			avio_context_free(&avio); // opened by me , manually close it
		}

		LOG(ERROR) << "avformat_open_input error  return " << ret << " desc " << errstr << " " << debugId;
		// no need to free ifmt_ctx herein ,  avformat_open_input can free it on its own including fmt_ctx, fmt_ctx->pb, fmt_ctx->pb->buffer

		return -1;
	}

	// fmt_ctx->probesize = 1024 * 1024 * 13;
	ret = avformat_find_stream_info(fmt_ctx, NULL);
	if (ret < 0)
	{
		LOG(ERROR) << "avformat_find_stream_info error return " << ret << " " << debugId;
		releaseFfmpegContext(fmt_ctx);
		return -1;
	}

	int videoStreamIndex = -1;
	int width = 0, height = 0, fps = 0, timebaseDen = 0, timebaseNum = 0;
	AVStream *videoStream = nullptr;
	for (int i = 0; i < fmt_ctx->nb_streams; i++)
	{
		AVStream *stream = fmt_ctx->streams[i];

		enum AVMediaType type = stream->codecpar->codec_type;
		if (type == AVMEDIA_TYPE_VIDEO)
		{
			if (stream->codecpar->width > 0 && stream->codecpar->height > 0)
			{
				width = stream->codecpar->width;
				height = stream->codecpar->height;
				fps = guessFps(stream->avg_frame_rate, stream->r_frame_rate);
				timebaseDen = stream->time_base.den;
				timebaseNum = stream->time_base.num;
				videoStreamIndex = i;
				videoStream = stream;

				*resFps = fps;
				*resWidth = width;
				*resHeight = height;
				*resTimebaseDen = timebaseDen;
				*resTimebaseNum = timebaseNum;
			}
			else
				LOG(WARNING) << " width or height is zero " << " " << debugId;
		}
		else
		{
			stream->discard = AVDISCARD_ALL;
			LOG(INFO) << "probably audio stream " << i << " codeId " << stream->codecpar->codec_id << " codecType" << stream->codecpar->codec_type << " " << debugId;
		}
	}

	VpMediaType encodeType = VpMediaTypeNone;
	if (videoStreamIndex >= 0)
	{
		LOG(INFO) << "media profile width " << width << " height " << height << " fps " << fps << " timebaseDen " << timebaseDen << " timebaseNum " << timebaseNum << " videoStreamIndex " << videoStreamIndex << " " << debugId;

		if (videoStream)
		{
			AVCodecContext *codec = videoStream->codec;
			AVCodecID codeId = AV_CODEC_ID_NONE;
			if (codec)
			{
				codeId = codec->codec_id;
			}
			else
			{
				LOG(ERROR) << "empty AVCodecContext " << " " << debugId;
			}
			AVCodec *avcodecCode = nullptr;
			if (codeId != AV_CODEC_ID_NONE)
				avcodecCode = avcodec_find_decoder(codeId);

			if (avcodecCode)
			{
				auto codecContext = avcodec_alloc_context3(avcodecCode);
				codecContext->opaque = nullptr;
				if (codec)
					avcodec_copy_context(codecContext, codec);

				*resCodecContext = codecContext;
				*resCodec = avcodecCode;
			}
			else
			{
				LOG(ERROR) << "empty avcodecCode " << codeId << " " << debugId;
			}

			AVCodecParameters *par = videoStream->codecpar;
			if (par)
			{
				if (par->codec_id == AV_CODEC_ID_H264)
				{
					encodeType = VpMediaTypeH264;
				}
				else if (par->codec_id == AV_CODEC_ID_H265)
				{
					encodeType = VpMediaTypeH265;
				}
			}
			else
			{
				LOG(ERROR) << "empty codecpar." << videoStreamIndex << " " << debugId;
			}
		}
	}
	else
	{
		LOG(ERROR) << "cann't get video profile informatio streamId " << " " << debugId;
		releaseFfmpegContext(fmt_ctx);
		return -1;
	}

	if (encodeType != VpMediaTypeH265)
	{
		releaseFfmpegContext(fmt_ctx);
		return 1; // no need to re-encode.
	}

	std::vector<AVPacket *> oneBatch;
	// DtsMonotoneIncrGuarantee dtsMonoGuarantee(90000, fps);
	for (;;)
	{
		AVPacket *packet = av_packet_alloc();
		if (packet == NULL)
			break;

		if ((ret = av_read_frame(fmt_ctx, packet)) < 0)
		{
			av_packet_unref(packet);
			av_free(packet);
			LOG(ERROR) << "av_read_frame failed " << ret << " " << debugId;
			break;
		}

		if (packet->stream_index != videoStreamIndex)
		{
			av_packet_unref(packet);
			av_free(packet);
			continue;
		}

		if (packet->flags == AV_PKT_FLAG_KEY)
		{
			if (oneBatch.size() > 0)
			{
				frames->push_back(oneBatch);
				oneBatch.clear();
			}
		}

		oneBatch.push_back(packet);
	}

	if (oneBatch.size() > 0)
	{
		frames->push_back(oneBatch);
		oneBatch.clear();
	}

	releaseFfmpegContext(fmt_ctx);
	return 0;
}

int SegmentReencode::readDataCallback(void *opaque, unsigned char *buffer, int len)
{
	SR_FFMPEG_READ_DATA_PARAM *param = (SR_FFMPEG_READ_DATA_PARAM *)opaque;
	if (param == nullptr)
		return -1;

	if (param->_offset >= param->_data->size())
		return -1;

	int toRead = param->_data->size() - param->_offset;
	if (toRead > len)
		toRead = len;
	memcpy(buffer, param->_data->c_str() + param->_offset, toRead);
	param->_offset += toRead;
	return toRead;
}

long long guessFps(AVRational avg, AVRational real)
{
	long long fps = 0;
	if (avg.den > 0)
	{
		fps = static_cast<long long>(av_q2d(avg));
	}

	if (fps <= 0 && real.den > 0)
	{
		fps = static_cast<long long>(av_q2d(real));
	}

	if (fps <= 0 || fps > 100)
	{
		LOG(WARNING) << "wrong fps. avg " << static_cast<int>(av_q2d(avg)) << " real " << static_cast<int>(av_q2d(real));
	}

	return fps;
};

void releaseFfmpegContext(AVFormatContext *inputContext)
{
    if (inputContext)
    {
        if (inputContext->pb)
        {

            if (inputContext->pb->buffer)
            {

                av_freep(&inputContext->pb->buffer); // must free. suchuhui note .
                inputContext->pb->buffer = NULL;
            }
            avio_context_free(&inputContext->pb); // opened by me , manually close it
        }

        avformat_close_input(&inputContext);
        avformat_free_context(inputContext);
    }
}
