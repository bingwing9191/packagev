#pragma once

#ifdef PLATFORM_WINDOWS
#else
#define __stdcall
#endif

extern "C"
{
    //  图像处理完后的回调
    //	返回	:	当前没用到，返回为0即可。
    //	参数	:	handle              -   返回的句柄
    //              id                  -   流id号
    //              internal            -   内部数据
    typedef int(__stdcall *MODIFY_FRAME_DONE)(unsigned long long handle, unsigned long long id, void* internal);

    //	对象初始化
    //	返回	:	0                   -   成功
    //              -1                  -   失败  
    //	参数	:	handle              -   返回的句柄
    //              cbDone              -   图像处理完的回调函数
    int __stdcall modifyFrameInit(unsigned long long* handle, MODIFY_FRAME_DONE cbDone, int analysePerFrame, int maxProcessPacket);

    enum FRAME_TYPE
    {
        FRAME_TYPE_NONE,
        FRAME_TYPE_BGR24,
    };

    //	插入待处理的bgr帧数据
    //	返回	:	>= 0                -   成功，当前待处理的列表数
    //              -1                  -   失败  
    //	参数	:	handle              -   modifyFrameInit返回的句柄
    //              id                  -   流id号
    //              fps                 -   帧率，每秒多少帧，如25，代表每秒25帧。
    //              frameType           -   帧类型，当前只有FRAME_TYPE_BGR24    
    //              width               -   图像宽度,单位为像素
    //              height              -   图像高度,单位为像素
    //              url                 -   流相关的url，当前没有用，后面可能会用到
    //              frame               -   bgr帧数据。如果要进行图像处理（如画框），必须在frame上直接修改），且指向的内存不可释放。
    //              len                 -   bgr帧长度
    //              internal            -   内部数据,传回给MODIFY_FRAME_DONE时用到
    int  __stdcall modifyFramePushSimple(unsigned long long handle, unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height, unsigned char* frame, int len, void* internal);
}
