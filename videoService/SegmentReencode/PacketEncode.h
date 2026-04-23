#pragma once

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
#include <libavutil/opt.h>
}

// frame encoder
class PacketEncode
{
public:
    PacketEncode();

    ~PacketEncode();

    int init(bool encodeH264, unsigned int profile_level_id, float frame_rate, int bitrate, int width, int height, int videoEncodeGop, bool use_hardware);

    int encode(AVFrame *src, AVPacket *pkt);

private:
    void applyBitrateABR(AVCodecContext *codec_ctx, float frame_rate, int target_bitrate, int videoEncodeGop);

private:
    AVCodecContext *_codec_ctx;
    AVCodec *_codec;
};
