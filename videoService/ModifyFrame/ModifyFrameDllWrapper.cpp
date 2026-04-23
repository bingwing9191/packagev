#include "glog/logging.h" 
#include "./ModifyFrameDllWrapper.h"
#include "./Common/Utility.h"
#include <string>

#ifdef PLATFORM_WINDOWS
#include <windows.h>
#endif

///#define USE_MOCK
#define MAX_DEPOSITE_LIST 10

#ifdef USE_MOCK
MODIFY_FRAME_DONE modifyFrameDone = nullptr;
#endif

ModifyFrameDllWrapper::ModifyFrameDllWrapper()
{
    handle = 0;
    dllHandle = 0;
    modifyFrameInit = nullptr;
    modifyFramePush = nullptr;
    modifyFramePushByData = nullptr;
}

ModifyFrameDllWrapper::~ModifyFrameDllWrapper()
{
    if (dllHandle)
    {
#ifdef PLATFORM_WINDOWS
        FreeLibrary((HMODULE)dllHandle);
#endif

        dllHandle = 0;
    }  
}

ModifyFrameDllWrapper* ModifyFrameDllWrapper::makeInstance()
{
    static ModifyFrameDllWrapper wrapper;
    return &wrapper;
}


    
int ModifyFrameDllWrapper::loadLibrary(MODIFY_FRAME_DONE callback)
{
#ifdef USE_MOCK        
    modifyFrameDone = callback;        
    LOG(INFO) << "loadLibrary . using mock";
    return 0;
#else

#ifdef PLATFORM_WINDOWS

    std::string path = getWorkPath();    
    path += OsLayer::getPathSlash();
    path += "lhs_pxVideoAnalyzeLib.dll";
        
    auto dll = LoadLibrary(path.c_str());
    if (dll == nullptr)
    {
        LOG(WARNING) << "LoadLibrary failed " << path;
        return -1;
    }
    else
        LOG(INFO) << "LoadLibrary success " << path;

    auto funcInit = (MODIFY_FRAME_INIT) ::GetProcAddress(dll, "modifyFrameInit");
    if (funcInit == nullptr)
    {
        LOG(ERROR) << "GetProcAddress failed modifyFrameInit";
        FreeLibrary(dll);
        return -1;
    }

    auto funcPush = (MODIFY_FRAME_PUSH_SIMPLE) ::GetProcAddress(dll, "modifyFramePushSimple");
    if (funcPush == nullptr)
    {
        LOG(ERROR) << "GetProcAddress failed modifyFramePushSimple";
        FreeLibrary(dll);
        return -1;
    }

    auto funcPushByData = (MODIFY_FRAME_PUSH_SIMPLE_BY_DATA) ::GetProcAddress(dll, "modifyFramePushSimpleByData");
    if (funcPushByData == nullptr)
    {
        LOG(WARNING) << "GetProcAddress failed modifyFramePushSimpleByData , ignore it "; 
    }

    unsigned long long h = 0;
            
    LOG(INFO) << "ready to modifyFrameInit";
    google::FlushLogFiles(google::GLOG_INFO);
    if (funcInit(&h, callback, 5, MAX_DEPOSITE_LIST) != 0)
    {
        LOG(ERROR) << "modifyFrameInit failed ";
        FreeLibrary(dll);
        google::FlushLogFiles(google::GLOG_INFO);
        return -1;
    }
    
    LOG(INFO) << "end modifyFrameInit success";
    google::FlushLogFiles(google::GLOG_INFO);

    dllHandle = (unsigned long long)dll;
    modifyFrameInit = funcInit;
    modifyFramePush = funcPush;
    modifyFramePushByData = funcPushByData;
    handle = h;

    return 0;
#endif
    return -1;

#endif
}
    
int ModifyFrameDllWrapper::modifyFramePushSimple(unsigned long long id, int fps, enum FRAME_TYPE frameType, const char* url, int width, int height, long long pts, unsigned char* frame, int len, void* internal)
{    
#ifdef USE_MOCK    
    for (int i = 0; i < 1920 * 3 * 10; ++i)
        frame[i] = 0xff;

    frameData frameData;
    frameData.m_fps = fps;
    frameData.m_frame = frame; frameData;
    frameData.m_frameId = pts;
    frameData.m_frameLen = len;
    frameData.m_frameType = frameType;
    frameData.m_handle = handle;
    frameData.m_height = height;
    frameData.m_id = id;
    frameData.m_internal = internal;
    frameData.m_url = url;
    frameData.m_width = width;

    modifyFrameDone(frameData);
    return 0;
#else
    if (modifyFramePush == nullptr)
        return -1;

    int list = 0;

    if (modifyFramePushByData)
    {
        frameData frameData;
        frameData.m_fps = fps;
        frameData.m_frame = frame; frameData;
        frameData.m_frameId = pts;
        frameData.m_frameLen = len;
        frameData.m_frameType = frameType;
        frameData.m_handle = handle;
        frameData.m_height = height;
        frameData.m_id = id;
        frameData.m_internal = internal;
        frameData.m_url = url;
        frameData.m_width = width;
        list = modifyFramePushByData(frameData);
    }
    else
        list = modifyFramePush(handle, id, fps, frameType, url, width, height, pts, frame, len, internal);

    int tolerate = MAX_DEPOSITE_LIST + 5;
    if (list > tolerate)
    {
        LOG(WARNING) << "modify frame . list deposite . " << " current list " << list << " . max tolerate " << tolerate;
        return list - tolerate;
    }
    else
        return 0;
#endif
}

