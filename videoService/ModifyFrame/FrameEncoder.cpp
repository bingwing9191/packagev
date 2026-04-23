#include "glog/logging.h" 
#include "./FrameEncoder.h"
#include "../StreamInput/OVpAvframeSmartPointer.h"

#include "libyuv/include/libyuv.h"
#include <libavutil/pixfmt.h>
#include <vector>
#include <string>
#include <assert.h>

#pragma comment(lib, "yuv.lib")

extern "C"
{
#include <libavutil/imgutils.h>
}

FrameEncoder::FrameEncoder()
{    	
    _alive = false;
    _encoder_pix_fmt = AV_PIX_FMT_NONE;
    _codec_ctx = nullptr;    
    _codec = nullptr;      
    _videoWidth = _videoHeight = 0;
    _raw_picture = nullptr; 
}

FrameEncoder::~FrameEncoder()
{
    if (_codec_ctx)
    {
        avcodec_close(_codec_ctx);
        av_free(_codec_ctx);
        _codec_ctx = NULL;
        _codec = NULL;
    }

    if (_raw_picture)
    {
        av_frame_free(&_raw_picture);
        _raw_picture = nullptr;
    }
}

int FrameEncoder::initAvframe()
{
    _raw_picture = av_frame_alloc();
    if (_raw_picture == nullptr)
        return -1;
    _raw_picture->format = _encoder_pix_fmt;// AV_PIX_FMT_YUV420P;
    _raw_picture->width = _videoWidth;
    _raw_picture->height = _videoHeight;
    int ret = av_image_check_size(_videoWidth, _videoHeight, 0, NULL);
    assert(ret >= 0);

    ret = av_image_fill_linesizes(_raw_picture->linesize, /*AV_PIX_FMT_YUV420P*/_encoder_pix_fmt, _videoWidth);
    assert(ret >= 0);
    for (int align = 1, i = 0; i < 4; i++)
        _raw_picture->linesize[i] = FFALIGN(_raw_picture->linesize[i], align);
    return 0;
}

int FrameEncoder::init(enum AVCodecType codec_type, unsigned int profile_level_id, float frame_rate, int bitrate, int width, int height, int videoEncodeGop, bool use_hardware)
{
    // 列出所有候选的编码器名称
    std::vector<std::string> encoder_name_list;
    enum AVCodecID codec_id = AV_CODEC_ID_NONE;
    if (codec_type == AVCodecType_H264)
    {
        // 优先使用h264硬编码（http://blog.csdn.net/ww506772362/article/details/49865437 在FFMPEG 中使用qsv编码器）
        if (use_hardware)
        {
            encoder_name_list.push_back("h264_nvenc");
            encoder_name_list.push_back("nvenc_h264");
            encoder_name_list.push_back("h264_qsv");
        }
        encoder_name_list.push_back("libx264");
        codec_id = AV_CODEC_ID_H264;
    }
    else if (codec_type == AVCodecType_H265)
    {
        // 优先使用h265硬编码（http://blog.csdn.net/ww506772362/article/details/49865437 在FFMPEG 中使用qsv编码器）
        if (use_hardware)
        {
            encoder_name_list.push_back("hevc_nvenc");
            encoder_name_list.push_back("nvenc_hevc");
            encoder_name_list.push_back("hevc_qsv");
        }
        encoder_name_list.push_back("libx265");
        codec_id = AV_CODEC_ID_H265; // H265：AV_CODEC_ID_HEVC(同AV_CODEC_ID_H265)
    }
    else // 未支持
    {
        return -1;
    }

    // 查找编码器并打开
    int ret = -1;
    AVCodec* codec = NULL;
    AVCodecContext* codec_ctx = NULL;
    for (int i = 0; i < encoder_name_list.size() + 1; i++)
    {
        if (i < encoder_name_list.size())
            codec = avcodec_find_encoder_by_name(encoder_name_list[i].c_str());
        else if (codec_id != AV_CODEC_ID_NONE)
            codec = avcodec_find_encoder(codec_id);
        if (!codec) // codec not found
            continue;

        codec_ctx = avcodec_alloc_context3(codec);

        codec_ctx->codec_id     = codec->id;
        codec_ctx->codec_type   = AVMEDIA_TYPE_VIDEO;
        codec_ctx->width        = width;
        codec_ctx->height       = height;
        codec_ctx->bit_rate     = bitrate;// 3000000;// put sample parameters   
        //codec_ctx->thread_count = 1; /*每一帧YUV数据编译为H264数据使用了单线程，所以得到的每一个Nalu含有完整的一副图像，便与接收与显示。
                                        http://www.jianshu.com/p/18aacec881c2*/

        if (strcmp(codec->name, "h264_qsv") == 0) // qsv编码器支持 QSV 和 NV12两种格式
            _encoder_pix_fmt = AV_PIX_FMT_NV12;
        else
            _encoder_pix_fmt = AV_PIX_FMT_YUV420P;
        codec_ctx->pix_fmt = _encoder_pix_fmt;

        /*设置 B 帧最大的数量，B帧为视频图片空间的前后预测帧， B 帧相对于 I、P 帧来说，压缩率比较大，也就是说相同码率的情况下，
          越多 B 帧的视频，越清晰，现在很多打视频网站的高清视频，就是采用多编码 B 帧去提高清晰度，
          但同时对于编解码的复杂度比较高，比较消耗性能与时间*/
        codec_ctx->max_b_frames = 0;//对应params->i_bframe。// 1; 3

        //设置 H264 中相关的参数
        //codec_ctx->me_range   = 16;
        //codec_ctx->max_qdiff  = 4;
        //codec_ctx->qcompress  = 0.6;
        codec_ctx->qmin = 10;
        codec_ctx->qmax = 51;

        // 如果设置了AVCodecContextAV_CODEC_FLAG_GLOBAL_HEADER就会导致x264_param_t参数中的b_repeat_header赋值为0
        // 在每个关键帧前放置SPS/PPS（！！防错性强），默认1。 （不要重复SPS/PPS了，因为在SDP中已经包含，而且IDR本身就最大，再加上SPS/PPS导致瞬间流量过大容易丢包!!!）
        //codec_ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER; //params->b_repeat_headers = 1;
        codec_ctx->flags &= ~AV_CODEC_FLAG_GLOBAL_HEADER; // AV_CODEC_FLAG_GLOBAL_HEADER：Place global headers in extradata instead of every keyframe. http://blog.csdn.net/dunken1988/article/details/45175635

        //params->b_annexb      = 0; // 1：默认，设置nalu前面为开始码（4字节）；0：设置nalu前面为4字节的nalu size
        codec_ctx->refs = 1; //params->i_frame_reference = 1;

#if 1
        //编码库的特殊偏好 Set Option
        AVDictionary* param = NULL;
        if (codec_ctx->codec_id == AV_CODEC_ID_H264) // H.264编码器
        {
            /* https://www.cnblogs.com/tocy/p/ffmpeg_h264_encode_guide.html ffmpeg与H264编码指南
            目前所有的预设按照编码速度降序排列为： ultrafast,superfast,veryfast,faster,fast,medium,slow,slower,veryslow,placebo
            缺省预设为medium,请忽略placebo因为它是毫无用处的
            */
#if 0
            // 通过--preset的参数调节编码速度和质量的平衡。 http://www.jianshu.com/p/1fa040249073
            av_dict_set(&param, "preset", "fast", 0);
            av_dict_set(&param, "tune", "zerolatency", 0); // 通过--tune的参数值指定片子的类型，是和视觉优化的参数，或有特别的情况。 http://www.jianshu.com/p/1fa040249073
            //av_dict_set(&param, "profile", "main", 0);

            x264_param_apply_profile(params, "baseline");
            x264_param_default_preset(params, "fast", "zerolatency"); // 即时编码方案。主要是zerolatency参数。zerolatency:零延迟
            //x264_param_default_preset(params, "veryfast", "zerolatency"); // 即时编码方案。主要是zerolatency参数。zerolatency:零延迟
            //x264_param_default_preset(params, "fast", "grain");
            //x264_param_default_preset(params, "superfast", "grain");
            //x264_param_default_preset(params, "veryfast", "grain");
#endif
            codec_ctx->profile = FF_PROFILE_H264_BASELINE;
            if (strcmp(codec->name, "libx264") == 0)
            {
                // http://blog.csdn.net/ytaosky/article/details/72820329

                // 参考libavcodec/libx264.c： static const AVOption options
                av_opt_set(codec_ctx->priv_data, "preset", "fast", 0); // slow
                av_opt_set(codec_ctx->priv_data, "tune", "zerolatency", 0);
                //av_opt_set(codec_ctx->priv_data, "profile", "baseline", 0);
                //av_opt_set(codec_ctx->priv_data, "level", "3.0", 0);
                av_opt_set(codec_ctx->priv_data, "b-pyramid", "none", 0); //禁止B帧作为参考帧

                //av_opt_set(codec_ctx->priv_data, "x264opts", "crf=26:vbv-maxrate=728:vbv-bufsize=3640:keyint=25", 0);

                //params->rc.i_lookahead = 0; // Number of frames to look ahead for frametype and ratecontrol 预测frametype和ratecontrol的帧数
                //av_opt_set_int(codec_ctx->priv_data, "rc-lookahead", 0, 0);
            }
            else if (strcmp(codec->name, "h264_nvenc") == 0
                || strcmp(codec->name, "nvenc_h264") == 0
                || strcmp(codec->name, "h264_qsv") == 0) // h264硬编码器
            {
                //av_opt_set(codec_ctx->priv_data, "preset", "veryfast", 0);
                av_opt_set_int(codec_ctx->priv_data, "async_depth", 2, 0);
                av_opt_set(codec_ctx->priv_data, "profile", "baseline", 0);
                //av_opt_set_int(codec_ctx->priv_data, "pic_timing_sei", 1, 0);
                //av_opt_set_int(codec_ctx->priv_data, "single_sei_nal_unit", 1, 0);
            }
        }
        //else if (codec_ctx->codec_id == AV_CODEC_ID_H265) // H.265编码器
        //{
        //    av_dict_set(&param, "preset", "ultrafast", 0);
        //    av_dict_set(&param, "tune", "zero-latency", 0);
        //}

        //av_opt_set(codec_ctx->priv_data, /*"preset"*/"libvpx-1080p.ffpreset", /*"slow"*/NULL, 0); 
#endif

        //打开编码器  
        applyBitrateABR(codec_ctx, frame_rate, bitrate, videoEncodeGop);
        ret = avcodec_open2(codec_ctx, codec, NULL);
        if (ret == 0)
        {
            _codec = codec;
            _codec_ctx = codec_ctx;
            LOG(INFO) << "FFVideoEncoder::Open() avcodec_open2() success! codec name: " << codec->name << " code id " << codec->id;
            break;
        }
        else //if (ret != 0) // 打开编码库失败
        {
            char errorinfo[512] = { 0 };
            av_strerror(ret, errorinfo, sizeof(errorinfo));
            LOG(INFO) << "FFVideoEncoder::Open() avcodec_open2() falied! codec name: " << codec->name << " code id " << codec->id << " error info " << errorinfo;

            //avcodec_close(codec_ctx);
            av_free(codec_ctx);
            codec_ctx = NULL;
            continue;
        }
    }

    _videoWidth = width;
    _videoHeight = height;

    return initAvframe();
    //if (param)
    //    av_free(param);
}

//================================================================================//
// 编码参数设置相关
//================================================================================//
// 动态码率方案：ABR+VBV
#define RC_MARGIN 6000	//10000 // bits per sec
#define IDR_INTERVAL_SEC	(0.5)//(10)	 //(6)	// IDR关键帧间隔，单位秒

void FrameEncoder::applyBitrateABR(AVCodecContext* codec_ctx, float frame_rate, int target_bitrate, int videoEncodeGop)
{
    // 参考libavcodec/libx264.c reconfig_encoder()!!!

    //================================================================================//
    // 设置由帧率
    //================================================================================//
    assert(frame_rate > 0);
    /*
        _frame_rate = frame_rate;
    _frame_count = 0;
    _frame_index_vfu1 = (int)(frame_rate * 2);
    _frame_index_vfu2 = (int)(frame_rate * 4);
    _last_timestamp = 0;
    */

    //
    //codec_ctx->time_base.num   = 1;
    //codec_ctx->time_base.den   = frame_rate;
    codec_ctx->time_base.num = 1000;
    codec_ctx->time_base.den = (int)(frame_rate * 1000 + .5); // frame_rate可能带小数! fps den 设成1000提高精度!
    /// suchuhui note : i think there is no need to set the time base in most case . 

    codec_ctx->gop_size = (int)(frame_rate * (float)videoEncodeGop / 1000); //对应params->i_keyint_max; // 在此间隔设置IDR（可作为seek定位点）关键帧。画面一顿一顿的问题，默认250 （注：一顿一顿有可能是因为丢帧导致）
    if (codec_ctx->gop_size <= 0)
    {
        LOG(WARNING) << "video encode gops is zero , adjust to 1 frame";
        codec_ctx->gop_size = 1;
    }
    codec_ctx->keyint_min = codec_ctx->gop_size / 10;// 对应params->i_keyint_min = params->i_keyint_max / 10;	// Scenecuts closer together than this are coded as I, not IDR. 场景切换少于此值编码位I, 而不是 IDR。默认25


    //================================================================================//
    // 设置由码率
    //================================================================================//
    float bitrate = (float)target_bitrate * 0.92f;
    if (bitrate > RC_MARGIN)
        bitrate -= RC_MARGIN;

    // X264_RC_CRF和i_bitrate互斥，当i_bitrate>0时自动为X264_RC_ABR，否则为X264_RC_CRF！ 
    // X264_RC_ABR(平均码率)  X264_RC_CQP(恒定质量)  X264_RC_CRF(恒定码率)

    //params->rc.i_rc_method = X264_RC_ABR;
    //params->rc.i_bitrate = (int)(bitrate / 1000);
    //params->rc.f_rate_tolerance = 0.1f;
    codec_ctx->bit_rate = (int64_t)bitrate; // codec_ctx->bit_rate>0则自动为X264_RC_ABR

    // http://blog.csdn.net/chenchong_219/article/details/43941655
    // 对于某些特殊场景编码，例如电脑屏幕编码，它的特点是I帧纹理细节丰富，编码数据极大，P帧变化很小或者根本没变化，p帧数据很小。
    // 这种情况，如果不设置vbv参数（保持缺省值0），I帧数据压不下来，码流会周期性的高低变动；有可能造成网络拥塞，数据包丢失，解码端花屏。

    // VBR参数。 使用VBV会降低视频质量，只在真正需要的才设定它!!!（只要使用了任何–vbv-开头的选项就会开启VBR）
    //params->rc.i_vbv_max_bitrate = (int)((bitrate + RC_MARGIN / 2) / 1000); // 平均码率模式下，最大瞬时码率，默认0(与-B设置相同)。以单位Kbit,在x264中,1kbit等于1000bit，而非1024bit!!!
    //params->rc.i_vbv_buffer_size = params->rc.i_vbv_max_bitrate;
    //params->rc.f_vbv_buffer_init = 0.3f;//0.1f;//0.5f;
    codec_ctx->rc_max_rate = (bitrate + RC_MARGIN / 2);
    codec_ctx->rc_buffer_size = codec_ctx->rc_max_rate;

    //params->rc.i_lookahead = 0; // Number of frames to look ahead for frametype and ratecontrol 预测frametype和ratecontrol的帧数
}

// 图像格式转换，调用ImgConvert()前必须为dst分配内存。成功返回0，失败返回-1。
int FrameEncoder::imgConvert(const Picture& src, enum AVPixelFormat dst_fmt, Picture& dst)
{
    dst.pixel_fmt = dst_fmt;
    dst.width = src.width;
    dst.height = src.height;
    dst.timestamp = src.timestamp;

    if (dst_fmt == AV_PIX_FMT_YUV420P)
    {
        dst.strides[0] = dst.width;		// Y
        dst.strides[1] = dst.width / 2;	// U Cr
        dst.strides[2] = dst.width / 2;	// V Cb
        dst.strides[3] = 0;
        //
        int data_len = dst.width * dst.height * 3 / 2;
        dst.planes[0] = (uint8_t*)malloc(data_len);                 // Y
        dst.planes[1] = dst.planes[0] + dst.width * dst.height;     // U Cr
        dst.planes[2] = dst.planes[1] + dst.width * dst.height / 4; // V Cb
        dst.planes[3] = NULL;

        // RGB24/BGR24转YUV420P
        if (src.pixel_fmt == AV_PIX_FMT_RGB24 /*&& dst_fmt == AV_PIX_FMT_YUV420P*/) // RGB24转YUV420P
        {
            //assert(0);// libyuv::RGB24ToI420可能需要和libyuv::RAWToI420倒过来使用，因为libyuv::RGB24ToI420可能是处理BGR！！！libyuv::RAWToI420可能是处理RGB！！！【猜测正确！】
            int ret = libyuv::RAWToI420(src.planes[0], src.strides[0]
                , dst.planes[0], dst.strides[0]
                , dst.planes[1], dst.strides[1]
                , dst.planes[2], dst.strides[2]
                , src.width, src.height);
            return ret;
        }
        else if (src.pixel_fmt == AV_PIX_FMT_BGR24 /*&& dst_fmt == AV_PIX_FMT_YUV420P*/) // BGR24转YUV420P
        {
            //assert(0);// libyuv::RGB24ToI420可能需要和libyuv::RAWToI420倒过来使用，因为libyuv::RGB24ToI420可能是处理BGR！！！libyuv::RAWToI420可能是处理RGB！！！【猜测正确！】
            int ret = libyuv::RGB24ToI420(src.planes[0], src.strides[0]
                , dst.planes[0], dst.strides[0]
                , dst.planes[1], dst.strides[1]
                , dst.planes[2], dst.strides[2]
                , src.width, src.height);
            return ret;
        }
        else
        {
            free(dst.planes[0]);
            return -1;
        }
    }
    else if (dst_fmt == AV_PIX_FMT_NV12)
    {
        // RGB24/BGR24/YUV420P转NV12
        if (src.pixel_fmt == AV_PIX_FMT_RGB24 || src.pixel_fmt == AV_PIX_FMT_BGR24)
        {
            Picture i420;
            int ret = imgConvert(src, AV_PIX_FMT_YUV420P, i420);
            assert(ret == 0);
            ret = imgConvert(i420, AV_PIX_FMT_NV12, dst);
            assert(ret == 0);
            free(i420.planes[0]);
            return ret;
        }
        else if (src.pixel_fmt == AV_PIX_FMT_YUV420P /*&& dst_fmt == AV_PIX_FMT_NV12*/) // YUV420P转NV12【OK】
        {
            dst.strides[0] = dst.width;     // Y
            dst.strides[1] = dst.width;     // U(Cr) and V(Cb)   width/2 + width/2
            dst.strides[2] = dst.strides[3] = 0;
            //
            int data_len = dst.width * dst.height * 3 / 2;
            dst.planes[0] = (uint8_t*)malloc(data_len);                 // Y
            dst.planes[1] = dst.planes[0] + dst.width * dst.height;     // U(Cr) and V(Cb)
            dst.planes[2] = dst.planes[3] = NULL;

            int ret = libyuv::I420ToNV12(src.planes[0], src.strides[0]
                , src.planes[1], src.strides[1]
                , src.planes[2], src.strides[2]
                , dst.planes[0], dst.strides[0]
                , dst.planes[1], dst.strides[1]
                , src.width, src.height);
            return ret;
        }
        else
            return -1;
    }
    else
    {
        return -1;
    }

#if 0
    // YUV420P转RGB24/BGR24
    if (src.pixel_fmt == AV_PIX_FMT_YUV420P && dst_fmt == AV_PIX_FMT_RGB24) // YUV420P转RGB24
    {
        assert(dst.planes[0] != NULL); // save rgb
        assert(dst.planes[1] == NULL && dst.planes[2] == NULL && dst.planes[3] == NULL);
        assert(dst.strides[0] == dst.width * 3);
        assert(dst.strides[1] == 0 && dst.strides[2] == 0 && dst.strides[3] == 0);

        assert(0);// libyuv::I420ToRGB24可能需要和libyuv::I420ToRAW倒过来使用，因为libyuv::I420ToRGB24可能是处理BGR！！！libyuv::I420ToRAW可能是处理RGB！！！
        int ret = libyuv::I420ToRAW(src.planes[0], src.strides[0]
            , src.planes[1], src.strides[1]
            , src.planes[2], src.strides[2]
            , dst.planes[0], dst.strides[0]
            , src.width, src.height);
        return ret;
    }
    else if (src.pixel_fmt == AV_PIX_FMT_YUV420P && dst_fmt == AV_PIX_FMT_BGR24) // YUV420P转BGR24
    {
        assert(dst.planes[0] != NULL); // save bgr
        assert(dst.planes[1] == NULL && dst.planes[2] == NULL && dst.planes[3] == NULL);
        assert(dst.strides[0] == dst.width * 3);
        assert(dst.strides[1] == 0 && dst.strides[2] == 0 && dst.strides[3] == 0);

        assert(0);// libyuv::I420ToRGB24可能需要和libyuv::I420ToRAW倒过来使用，因为libyuv::I420ToRGB24可能是处理BGR！！！libyuv::I420ToRAW可能是处理RGB！！！
        int ret = libyuv::I420ToRGB24(src.planes[0], src.strides[0]
            , src.planes[1], src.strides[1]
            , src.planes[2], src.strides[2]
            , dst.planes[0], dst.strides[0]
            , src.width, src.height);
        return ret;
    }
    else
    {
        assert(0); // 暂不支持
        return -1;
    }
#endif
}

int FrameEncoder::encodeRgb(PxPixelFormat inputFormat, const char* data, AVPacket* pkt)
{
    if (pkt == nullptr)
        return -1;

    Picture src;
    memset(&src, 0, sizeof(src));
    src.planes[0] = (unsigned char*)data;
    src.strides[0] = _videoWidth * 3;           
    src.width = _videoWidth;
    src.height = _videoHeight;
    if (inputFormat == PIX_FMT_BGR24)
        src.pixel_fmt = AV_PIX_FMT_BGR24;
    
    Picture dst;
    if (imgConvert(src, _encoder_pix_fmt, dst) != 0)
    {
        LOG(ERROR) << "imgConvert failed " << inputFormat << " " << src.pixel_fmt ;
        return -1;
    }        

    auto ret = encodeYUVFrame(dst, pkt);        
    free(dst.planes[0]);
    return ret;
}

int FrameEncoder::encodeYUVFrame(const Picture& raw_pic, AVPacket* pkt)
{
    assert(raw_pic.pixel_fmt == _encoder_pix_fmt);
    assert(raw_pic.strides[0] == _raw_picture->linesize[0]);
    assert(raw_pic.strides[1] == _raw_picture->linesize[1]);
    assert(raw_pic.strides[2] == _raw_picture->linesize[2]);
    assert(raw_pic.strides[3] == _raw_picture->linesize[3] && raw_pic.strides[3] == 0);

    // 参考libavcodec/libx264.c X264_frame()
    // 控制是否输出IDR帧。sends an I frame at 2 seconds and 4 seconds after the beginning of the call
    //_raw_picture->pict_type = (this->IsCurrentNeedIFrame() ? X264_TYPE_IDR : X264_TYPE_AUTO);
    
    _raw_picture->pict_type = AV_PICTURE_TYPE_NONE;//  (this->IsCurrentNeedIFrame() ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE);

    _raw_picture->data[0] = raw_pic.planes[0];
    _raw_picture->data[1] = raw_pic.planes[1];
    _raw_picture->data[2] = raw_pic.planes[2];
    _raw_picture->data[3] = raw_pic.planes[3];
    _raw_picture->pts = raw_pic.timestamp; // suchuhui note : i think there is no need to set the pts in most case . 

    assert(_raw_picture->format != AV_PIX_FMT_NONE);
    assert(_raw_picture->width != 0);
    assert(_raw_picture->height != 0);

#if 0 // test
    AVFrame *frame = av_frame_alloc();
    frame->format = _codec_ctx->pix_fmt;
    frame->width = _codec_ctx->width;
    frame->height = _codec_ctx->height;
    int ret2 = av_image_alloc(frame->data, frame->linesize, _codec_ctx->width, _codec_ctx->height,
        _codec_ctx->pix_fmt, 32);
    static int i = 0;
    /* prepare a dummy image */
    /* Y */
    for (int y = 0; y < _codec_ctx->height; y++) {
        for (int x = 0; x < _codec_ctx->width; x++) {
            frame->data[0][y * frame->linesize[0] + x] = x + y + i * 3;
        }
    }
    /* Cb and Cr */
    for (int y = 0; y < _codec_ctx->height / 2; y++) {
        for (int x = 0; x < _codec_ctx->width / 2; x++) {
            frame->data[1][y * frame->linesize[1] + x] = 128 + y + i * 2;
            frame->data[2][y * frame->linesize[2] + x] = 64 + x + i * 5;
        }
    }
    frame->pts = i++;
#endif
    
    //编码
    int got_packet = 0;
    int ret = avcodec_encode_video2(_codec_ctx, pkt, /*frame*/_raw_picture, &got_packet);
    
    if (ret < 0)
    {
        // libavcodec/utils.c::avcodec_encode_video2()提示以下错误：
        // AVFrame.format is not set
        // AVFrame.width or height is not set

        // x264_encoder_encode()出错

        char errorinfo[512] = { 0 };
        av_strerror(ret, errorinfo, sizeof(errorinfo));
        printf("FFVideoEncoder::__EncodeYUVFrame() avcodec_encode_video2() error: %s\n", errorinfo);
        assert(0);
    }
    if (got_packet)
    {
#ifdef TEST_FFVIDEO_ENCODER
        fwrite(pkt.data, 1, pkt.size, gFp);
        fwrite("                                                                                ", 1, 80, gFp);
#endif
        
        ///av_packet_unref(&pkt); 

    }
    
    return (got_packet ? 0 : -1);
}

bool FrameEncoder::isAlive()
{
    return _alive;
}

void FrameEncoder::setAlive(bool alive)
{
    _alive = alive;
}
