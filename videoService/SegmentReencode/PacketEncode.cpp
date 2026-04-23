#include "glog/logging.h"
#include "./PacketEncode.h"
#include "../StreamInput/OVpAvframeSmartPointer.h"

#include "../libyuv/include/libyuv.h"

#include <libavutil/pixfmt.h>
#include <vector>
#include <string>
#include <assert.h>

extern "C"
{
#include <libavutil/imgutils.h>
}

PacketEncode::PacketEncode()
{
    _codec_ctx = nullptr;
    _codec = nullptr;
}

PacketEncode::~PacketEncode()
{
    if (_codec_ctx)
    {
        avcodec_close(_codec_ctx);
        av_free(_codec_ctx);
        _codec_ctx = NULL;
        _codec = NULL;
    }
}

int PacketEncode::init(bool encodeH264, unsigned int profile_level_id, float frame_rate, int bitrate, int width, int height, int videoEncodeGop, bool use_hardware)
{
    // �г����к�ѡ�ı���������
    std::vector<std::string> encoder_name_list;
    enum AVCodecID codec_id = AV_CODEC_ID_NONE;
    if (encodeH264)
    {
        // ����ʹ��h264Ӳ���루http://blog.csdn.net/ww506772362/article/details/49865437 ��FFMPEG ��ʹ��qsv��������
        if (use_hardware)
        {
            encoder_name_list.push_back("h264_nvenc");
            encoder_name_list.push_back("nvenc_h264");
            encoder_name_list.push_back("h264_qsv");
        }
        encoder_name_list.push_back("libx264");
        codec_id = AV_CODEC_ID_H264;
    }
    else
    {
        // ����ʹ��h265Ӳ���루http://blog.csdn.net/ww506772362/article/details/49865437 ��FFMPEG ��ʹ��qsv��������
        if (use_hardware)
        {
            encoder_name_list.push_back("hevc_nvenc");
            encoder_name_list.push_back("nvenc_hevc");
            encoder_name_list.push_back("hevc_qsv");
        }
        encoder_name_list.push_back("libx265");
        codec_id = AV_CODEC_ID_H265; // H265��AV_CODEC_ID_HEVC(ͬAV_CODEC_ID_H265)
    }

    // ���ұ���������
    int ret = -1;
    AVCodec *codec = NULL;
    AVCodecContext *codec_ctx = NULL;
    for (int i = 0; i < encoder_name_list.size() + 1; i++)
    {
        if (i < encoder_name_list.size())
            codec = avcodec_find_encoder_by_name(encoder_name_list[i].c_str());
        else if (codec_id != AV_CODEC_ID_NONE)
            codec = avcodec_find_encoder(codec_id);
        if (!codec) // codec not found
            continue;

        codec_ctx = avcodec_alloc_context3(codec);

        codec_ctx->codec_id = codec->id;
        codec_ctx->codec_type = AVMEDIA_TYPE_VIDEO;
        codec_ctx->width = width;
        codec_ctx->height = height;
        codec_ctx->bit_rate = bitrate; // 3000000;// put sample parameters
                                       // codec_ctx->thread_count = 1; /*ÿһ֡YUV���ݱ���ΪH264����ʹ���˵��̣߳����Եõ���ÿһ��Nalu����������һ��ͼ�񣬱����������ʾ��
                                       // www.jianshu.com/p/18aacec881c2*/

        if (strcmp(codec->name, "h264_qsv") == 0) // qsv������֧�� QSV �� NV12���ָ�ʽ
            codec_ctx->pix_fmt = AV_PIX_FMT_NV12;
        else
            codec_ctx->pix_fmt = AV_PIX_FMT_YUV420P;

        /*���� B ֡����������B֡Ϊ��ƵͼƬ�ռ��ǰ��Ԥ��֡�� B ֡����� I��P ֡��˵��ѹ���ʱȽϴ�Ҳ����˵��ͬ���ʵ�����£�
          Խ�� B ֡����Ƶ��Խ���������ںܶ����Ƶ��վ�ĸ�����Ƶ�����ǲ��ö���� B ֡ȥ��������ȣ�
          ��ͬʱ���ڱ����ĸ��ӶȱȽϸߣ��Ƚ�����������ʱ��*/
        codec_ctx->max_b_frames = 0; //��Ӧparams->i_bframe��// 1; 3

        //���� H264 ����صĲ���
        // codec_ctx->me_range   = 16;
        // codec_ctx->max_qdiff  = 4;
        // codec_ctx->qcompress  = 0.6;
        codec_ctx->qmin = 10;
        codec_ctx->qmax = 51;

        // ���������AVCodecContextAV_CODEC_FLAG_GLOBAL_HEADER�ͻᵼ��x264_param_t�����е�b_repeat_header��ֵΪ0
        // ��ÿ���ؼ�֡ǰ����SPS/PPS������������ǿ����Ĭ��1�� ����Ҫ�ظ�SPS/PPS�ˣ���Ϊ��SDP���Ѿ�����������IDR����������ټ���SPS/PPS����˲�������������׶���!!!��
        // codec_ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER; //params->b_repeat_headers = 1;
        codec_ctx->flags &= ~AV_CODEC_FLAG_GLOBAL_HEADER; // AV_CODEC_FLAG_GLOBAL_HEADER��Place global headers in extradata instead of every keyframe. http://blog.csdn.net/dunken1988/article/details/45175635

        /// params->b_annexb      = 1; // 1��Ĭ�ϣ�����naluǰ��Ϊ��ʼ�루4�ֽڣ���0������naluǰ��Ϊ4�ֽڵ�nalu size
        codec_ctx->refs = 1; // params->i_frame_reference = 1;

#if 1
        //����������ƫ�� Set Option
        AVDictionary *param = NULL;
        if (codec_ctx->codec_id == AV_CODEC_ID_H264) // H.264������
        {
            /* https://www.cnblogs.com/tocy/p/ffmpeg_h264_encode_guide.html ffmpeg��H264����ָ��
            Ŀǰ���е�Ԥ�谴�ձ����ٶȽ�������Ϊ�� ultrafast,superfast,veryfast,faster,fast,medium,slow,slower,veryslow,placebo
            ȱʡԤ��Ϊmedium,�����placebo��Ϊ���Ǻ����ô���
            */
#if 0
            // ͨ��--preset�Ĳ������ڱ����ٶȺ�������ƽ�⡣ http://www.jianshu.com/p/1fa040249073
            av_dict_set(&param, "preset", "fast", 0);
            av_dict_set(&param, "tune", "zerolatency", 0); // ͨ��--tune�Ĳ���ֵָ��Ƭ�ӵ����ͣ��Ǻ��Ӿ��Ż��Ĳ����������ر������� http://www.jianshu.com/p/1fa040249073
            //av_dict_set(&param, "profile", "main", 0);

            x264_param_apply_profile(params, "baseline");
            x264_param_default_preset(params, "fast", "zerolatency"); // ��ʱ���뷽������Ҫ��zerolatency������zerolatency:���ӳ�
            //x264_param_default_preset(params, "veryfast", "zerolatency"); // ��ʱ���뷽������Ҫ��zerolatency������zerolatency:���ӳ�
            //x264_param_default_preset(params, "fast", "grain");
            //x264_param_default_preset(params, "superfast", "grain");
            //x264_param_default_preset(params, "veryfast", "grain");
#endif
            codec_ctx->profile = FF_PROFILE_H264_BASELINE;
            if (strcmp(codec->name, "libx264") == 0)
            {
                // http://blog.csdn.net/ytaosky/article/details/72820329

                // �ο�libavcodec/libx264.c�� static const AVOption options
                // av_opt_set(codec_ctx->priv_data, "preset", "fast", 0); // slow
                av_opt_set(codec_ctx->priv_data, "preset", "superfast", 0); // slow
                av_opt_set(codec_ctx->priv_data, "tune", "zerolatency", 0);
                // av_opt_set(codec_ctx->priv_data, "profile", "baseline", 0);
                // av_opt_set(codec_ctx->priv_data, "level", "3.0", 0);
                av_opt_set(codec_ctx->priv_data, "b-pyramid", "none", 0); //��ֹB֡��Ϊ�ο�֡

                // av_opt_set(codec_ctx->priv_data, "x264opts", "crf=26:vbv-maxrate=728:vbv-bufsize=3640:keyint=25", 0);

                // params->rc.i_lookahead = 0; // Number of frames to look ahead for frametype and ratecontrol Ԥ��frametype��ratecontrol��֡��
                // av_opt_set_int(codec_ctx->priv_data, "rc-lookahead", 0, 0);
            }
            else if (strcmp(codec->name, "h264_nvenc") == 0 || strcmp(codec->name, "nvenc_h264") == 0 || strcmp(codec->name, "h264_qsv") == 0) // h264Ӳ������
            {
                // av_opt_set(codec_ctx->priv_data, "preset", "veryfast", 0);
                av_opt_set_int(codec_ctx->priv_data, "async_depth", 2, 0);
                av_opt_set(codec_ctx->priv_data, "profile", "baseline", 0);
                // av_opt_set_int(codec_ctx->priv_data, "pic_timing_sei", 1, 0);
                // av_opt_set_int(codec_ctx->priv_data, "single_sei_nal_unit", 1, 0);
            }
        }
        // else if (codec_ctx->codec_id == AV_CODEC_ID_H265) // H.265������
        //{
        //     av_dict_set(&param, "preset", "ultrafast", 0);
        //     av_dict_set(&param, "tune", "zero-latency", 0);
        // }

        // av_opt_set(codec_ctx->priv_data, /*"preset"*/"libvpx-1080p.ffpreset", /*"slow"*/NULL, 0);
#endif

        //�򿪱�����
        applyBitrateABR(codec_ctx, frame_rate, bitrate, videoEncodeGop);
        ret = avcodec_open2(codec_ctx, codec, NULL);
        if (ret == 0)
        {
            _codec = codec;
            _codec_ctx = codec_ctx;
            LOG(INFO) << "FFVideoEncoder::Open() avcodec_open2() success! codec name: " << codec->name << " code id " << codec->id;

            google::FlushLogFiles(google::GLOG_INFO);
            break;
        }
        else // if (ret != 0) // �򿪱����ʧ��
        {
            char errorinfo[512] = {0};
            av_strerror(ret, errorinfo, sizeof(errorinfo));
            LOG(INFO) << "FFVideoEncoder::Open() avcodec_open2() falied! codec name: " << codec->name << " code id " << codec->id << " error info " << errorinfo;

            google::FlushLogFiles(google::GLOG_INFO);
            // avcodec_close(codec_ctx);
            av_free(codec_ctx);
            codec_ctx = NULL;

            LOG(INFO) << "FFVideoEncoder::Open() avcodec_open2() falied! after free . codec name: " << codec->name << " code id " << codec->id << " error info " << errorinfo;

            google::FlushLogFiles(google::GLOG_INFO);

            continue;
        }
    }

    return 0;
}

//================================================================================//
// ��������������
//================================================================================//
// ��̬���ʷ�����ABR+VBV
#define RC_MARGIN 6000         // 10000 // bits per sec
#define IDR_INTERVAL_SEC (0.5) //(10)	 //(6)	// IDR�ؼ�֡�������λ��

void PacketEncode::applyBitrateABR(AVCodecContext *codec_ctx, float frame_rate, int target_bitrate, int videoEncodeGop)
{
    // �ο�libavcodec/libx264.c reconfig_encoder()!!!

    //================================================================================//
    // ������֡��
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
    // codec_ctx->time_base.num   = 1;
    // codec_ctx->time_base.den   = frame_rate;
    codec_ctx->time_base.num = 1000;
    codec_ctx->time_base.den = (int)(frame_rate * 1000 + .5); // frame_rate���ܴ�С��! fps den ���1000��߾���!
    /// suchuhui note : i think there is no need to set the time base in most case .

    codec_ctx->gop_size = (int)(frame_rate * (float)videoEncodeGop / 1000); //��Ӧparams->i_keyint_max; // �ڴ˼������IDR������Ϊseek��λ�㣩�ؼ�֡������һ��һ�ٵ����⣬Ĭ��250 ��ע��һ��һ���п�������Ϊ��֡���£�
    if (codec_ctx->gop_size <= 0)
    {
        LOG(WARNING) << "video encode gops is zero , adjust to 1 frame";
        codec_ctx->gop_size = 1;
    }
    codec_ctx->keyint_min = codec_ctx->gop_size / 10; // ��Ӧparams->i_keyint_min = params->i_keyint_max / 10;	// Scenecuts closer together than this are coded as I, not IDR. �����л����ڴ�ֵ����λI, ������ IDR��Ĭ��25

    //================================================================================//
    // ����������
    //================================================================================//
    float bitrate = (float)target_bitrate * 0.92f;
    if (bitrate > RC_MARGIN)
        bitrate -= RC_MARGIN;

    // X264_RC_CRF��i_bitrate���⣬��i_bitrate>0ʱ�Զ�ΪX264_RC_ABR������ΪX264_RC_CRF��
    // X264_RC_ABR(ƽ������)  X264_RC_CQP(�㶨����)  X264_RC_CRF(�㶨����)

    // params->rc.i_rc_method = X264_RC_ABR;
    // params->rc.i_bitrate = (int)(bitrate / 1000);
    // params->rc.f_rate_tolerance = 0.1f;
    codec_ctx->bit_rate = (int64_t)bitrate; // codec_ctx->bit_rate>0���Զ�ΪX264_RC_ABR

    // http://blog.csdn.net/chenchong_219/article/details/43941655
    // ����ĳЩ���ⳡ�����룬���������Ļ���룬�����ص���I֡����ϸ�ڷḻ���������ݼ���P֡�仯��С���߸���û�仯��p֡���ݺ�С��
    // ������������������vbv����������ȱʡֵ0����I֡����ѹ�������������������Եĸߵͱ䶯���п����������ӵ�������ݰ���ʧ������˻�����

    // VBR������ ʹ��VBV�ή����Ƶ������ֻ��������Ҫ�Ĳ��趨��!!!��ֻҪʹ�����κΨCvbv-��ͷ��ѡ��ͻῪ��VBR��
    // params->rc.i_vbv_max_bitrate = (int)((bitrate + RC_MARGIN / 2) / 1000); // ƽ������ģʽ�£����˲ʱ���ʣ�Ĭ��0(��-B������ͬ)���Ե�λKbit,��x264��,1kbit����1000bit������1024bit!!!
    // params->rc.i_vbv_buffer_size = params->rc.i_vbv_max_bitrate;
    // params->rc.f_vbv_buffer_init = 0.3f;//0.1f;//0.5f;
    codec_ctx->rc_max_rate = (bitrate + RC_MARGIN / 2);
    codec_ctx->rc_buffer_size = codec_ctx->rc_max_rate;

    // params->rc.i_lookahead = 0; // Number of frames to look ahead for frametype and ratecontrol Ԥ��frametype��ratecontrol��֡��
}

int PacketEncode::encode(AVFrame *src, AVPacket *pkt)
{
    if (_codec_ctx == NULL)
        return -1;
        
    int got_packet = 0;
    int ret = avcodec_encode_video2(_codec_ctx, pkt, src, &got_packet);
    if (ret < 0)
    {
        // libavcodec/utils.c::avcodec_encode_video2()��ʾ���´���
        // AVFrame.format is not set
        // AVFrame.width or height is not set

        // x264_encoder_encode()����

        char errorinfo[512] = {0};
        av_strerror(ret, errorinfo, sizeof(errorinfo));
        LOG(ERROR) << "avcodec_encode_video2 failed " << ret << " " << errorinfo;
        return -1;
    }

    return (got_packet ? 0 : -1);
}
