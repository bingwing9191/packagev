#pragma once

enum FRAME_TYPE
{
    FRAME_TYPE_NONE,
    FRAME_TYPE_BGR24,
};

struct frameData
{
    unsigned long long m_handle;    //句柄
    unsigned long long m_id;        //流id号
    long long m_frameId;            //流图片id号
    unsigned char* m_frame;         // bgr帧数据
    int m_frameLen;                 //bgr帧长度
    void* m_internal;               //内部数据
    int m_width;                    //宽
    int m_height;                   //高
    const char* m_url;              //流相关的url
    enum FRAME_TYPE m_frameType;    //帧类型
    int m_fps;                      //fps
};

#ifdef PLATFORM_WINDOWS
#else

#define __stdcall

#endif

//  图像处理完后的回调
//	返回	:	当前没用到，返回为0即可。
//	参数	:	handle              -   返回的句柄
//              id                  -   流id号
//              internal            -   内部数据
typedef int(__stdcall *MODIFY_FRAME_DONE)(frameData data);

typedef int (__stdcall *MODIFY_FRAME_INIT) (unsigned long long* handle, MODIFY_FRAME_DONE cbDone, int analysePerFrame, int maxProcessPacket);

// frameId      -   it's actually a pts
typedef int(__stdcall *MODIFY_FRAME_PUSH_SIMPLE)(unsigned long long handle, unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height,
    long long frameId, unsigned char* frame, int len, void* internal);

typedef int (__stdcall *MODIFY_FRAME_PUSH_SIMPLE_BY_DATA)(frameData &data);

class ModifyFrameDllWrapper
{
public:
    static ModifyFrameDllWrapper* makeInstance();

    int loadLibrary(MODIFY_FRAME_DONE callback);

    int modifyFramePushSimple(unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height, long long pts, unsigned char* frame, int len, void* internal);

private:
    ModifyFrameDllWrapper();

    ~ModifyFrameDllWrapper();

private:
    unsigned long long handle;
    unsigned long long dllHandle;
    MODIFY_FRAME_INIT modifyFrameInit;
    MODIFY_FRAME_PUSH_SIMPLE modifyFramePush;
    MODIFY_FRAME_PUSH_SIMPLE_BY_DATA modifyFramePushByData;
};

