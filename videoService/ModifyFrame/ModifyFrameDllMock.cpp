#include "glog/logging.h" 
#include "./ModifyFrameDll.h"
#include "../../Common/Utility.h"

#define USE_MOCK

#ifdef USE_MOCK

MODIFY_FRAME_DONE modifyFrameDone = nullptr;

//	对象初始化
//	返回	:	0                   -   成功
//              -1                  -   失败  
//	参数	:	handle              -   返回的句柄
//              cbDone              -   图像处理完的回调函数
int modifyFrameInit(unsigned long long* handle, MODIFY_FRAME_DONE cbDone, int analysePerFrame, int maxProcessPacket)
{
    modifyFrameDone = cbDone;
    return 0;
}

//	插入待处理的bgr帧数据
//	返回	:	>= 0                -   成功，当前待处理的列表数
//              -1                  -   失败  
//	参数	:	handle              -   modifyFrameInit返回的句柄
//              id                  -   流id号
//              frameType           -   帧类型，当前只有FRAME_TYPE_BGR24
//              width               -   图像宽度,单位为像素
//              height              -   图像高度,单位为像素
//              url                 -   流相关的url，当前没有用，后面可能会用到
//              frame               -   bgr帧数据。如果要进行图像处理（如画框），必须在frame上直接修改），且指向的内存不可释放。
//              len                 -   bgr帧长度
//              internal            -   内部数据,传回给MODIFY_FRAME_DONE时用到
int modifyFramePushSimple(unsigned long long handle, unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height, unsigned char* frame, int len, void* internal)
{
    ///suchuhui . 
    for (int i = 0; i < 1920 * 3 * 10; ++i)
        frame[i] = 0xff;            

    modifyFrameDone(handle, id, internal);
    return 0;
}

#else

#include "./lhs_pxvideoanalyzelib.h"
#pragma comment(lib, "lhs_pxVideoAnalyzeLib.lib")    
static Lhs_pxVideoAnalyzeLib globalAnalyse;

//	对象初始化
//	返回	:	0                   -   成功
//              -1                  -   失败  
//	参数	:	handle              -   返回的句柄
//              cbDone              -   图像处理完的回调函数
int modifyFrameInit(unsigned long long* handle, MODIFY_FRAME_DONE cbDone, int analysePerFrame, int maxProcessPacket)
{
    auto start = gettimeofday();
    LOG(INFO) << "start globalAnalyse.modifyFrameInit";        
    google::FlushLogFiles(google::GLOG_INFO);

    auto ret = globalAnalyse.modifyFrameInit(handle, cbDone);

    auto end = gettimeofday();
    LOG(INFO) << "end globalAnalyse.modifyFrameInit . consume " << end - start << " ret " <<ret;
    google::FlushLogFiles(google::GLOG_INFO);

    return ret;
}

#include <iostream>

//	插入待处理的bgr帧数据
//	返回	:	>= 0                -   成功，当前待处理的列表数
//              -1                  -   失败  
//	参数	:	handle              -   modifyFrameInit返回的句柄
//              id                  -   流id号
//              frameType           -   帧类型，当前只有FRAME_TYPE_BGR24
//              width               -   图像宽度,单位为像素
//              height              -   图像高度,单位为像素
//              url                 -   流相关的url，当前没有用，后面可能会用到
//              frame               -   bgr帧数据。如果要进行图像处理（如画框），必须在frame上直接修改），且指向的内存不可释放。
//              len                 -   bgr帧长度
//              internal            -   内部数据,传回给MODIFY_FRAME_DONE时用到
int modifyFramePushSimple(unsigned long long handle, unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height, unsigned char* frame, int len, void* internal)
{   
    /*
    unsigned long long total = 0;
    for (int i = 0; i < len; ++i)
    {
        total += frame[i];
    }
    */

    auto start = gettimeofday();
    LOG(INFO) << "start globalAnalyse.modifyFramePushSimple id " << id << " fps " << fps << " url " << " width " << width << " height " << height << " frame " << (unsigned long long) frame << " len " << len << " internal " << (unsigned long long) internal;

    ///google::FlushLogFiles(google::GLOG_INFO);    

    auto ret = globalAnalyse.modifyFramePushSimple(handle, id, fps, frameType, url, width, height, frame, len, internal);
   
    auto end = gettimeofday();
    LOG(INFO) << "end globalAnalyse.modifyFramePushSimple . consume " << end - start << " ret " << ret;
    ///google::FlushLogFiles(google::GLOG_INFO);
    return ret;
}

#endif
