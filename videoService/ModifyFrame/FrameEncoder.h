#pragma once

#include "../VpDataSmartPointer.h"
#include "../StreamInput.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>        
#include <libavutil/opt.h>
}

// 视频编码类型
enum AVCodecType
{
    AVCodecType_Unknown = 0, // 未知
    AVCodecType_H264,   // H264编码
    AVCodecType_H265,   // H265编码
};


// 图像颜色空间类型
enum PxPixelFormat
{
    PIX_FMT_NONE = -1,
    PIX_FMT_YUV420P,    // YUV420P格式
    PIX_FMT_NV12,       // NV12格式
    PIX_FMT_BGR24,      // BGR 24位格式
    PIX_FMT_RGB24,      // RGB 24位格式
};

// 原始图像数据
typedef struct Picture
{
    enum AVPixelFormat pixel_fmt; // 图像颜色空间类型
    int      strides[4];    // 各个平面的行大小
    uint8_t* planes[4];     // 图像各平面数据

    int      width;         // 图像的宽度
    int      height;        // 图像的高度
    int64_t  timestamp;     // 图像的时间戳，即pts，timebase为1/90000
}Picture, I420Pic;


// frame encoder
class FrameEncoder
{
public:
	FrameEncoder();
	
	~FrameEncoder();

    int init(enum AVCodecType codec_type, unsigned int profile_level_id, float frame_rate, int bitrate, int width, int height, int videoEncodeGop, bool use_hardware);
        
    int encodeRgb(PxPixelFormat inputFormat, const char* data, AVPacket* pkt);

    bool isAlive();

    void setAlive(bool alive);   
    
private:
    //================================================================================//
    // 编码参数设置相关
    //================================================================================//
    // 动态码率方案：ABR+VBV
    void applyBitrateABR(AVCodecContext* codec_ctx, float frame_rate, int target_bitrate, int videoEncodeGop);

    // 图像格式转换，调用ImgConvert()前必须为dst分配内存。成功返回0，失败返回-1。
    int imgConvert(const Picture& src, enum AVPixelFormat dst_fmt, Picture& dst);

    int encodeYUVFrame(const Picture& raw_pic, AVPacket* pkt);

    int initAvframe();

private:	    
    enum AVPixelFormat _encoder_pix_fmt;
    AVFrame* _raw_picture;
    AVCodecContext* _codec_ctx;
    AVCodec*        _codec;
    int             _videoWidth;
    int             _videoHeight;    	
    bool _alive;
};

