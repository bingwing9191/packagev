#include "glog/logging.h" 
#include "./ModifyFrameMan.h"
#include "../Common.h"
#include "../../Common/Utility.h"
#include "../ParamConfig.h"
#include "./DecodeMan.h"
#include "./EncodeMan.h"
#include "../StreamInput/OVpDataSmartPointer.h"
#include "./ModifyFrameDllWrapper.h"
#include <assert.h>

ModifyFrameMan::ModifyFrameMan()
{
    decodeMan = new DecodeMan;
    encodeMan = new EncodeMan;
    delegateStreamMan = nullptr;
}

ModifyFrameMan::~ModifyFrameMan()
{
    if (decodeMan)
    {
        delete decodeMan;
        decodeMan = nullptr;
    }

    lockThreadParam.lock();
    for (auto& i : mulStreamInfo)
    {
        if (i.second != nullptr)
        {
            delete i.second;
            i.second = nullptr;
        }
    }
    mulStreamInfo.clear();
    lockThreadParam.unlock();
}

int ModifyFrameMan::init(StreamMan* delegate, int videoEncodeGop)
{
    if (ModifyFrameDllWrapper::makeInstance()->loadLibrary(&ModifyFrameMan::modifyFrameDone) != 0)
    {
        return -1;
    }
    else
        LOG(INFO) << "dll modifyFrameInit succeed ";

    delegateStreamMan = delegate;
    encodeMan->init(delegate, videoEncodeGop);
    rawBmpHandlerGenerator.setRawBitmapHandler(this);
    decodeMan->setBmpHandlerGenerator(&rawBmpHandlerGenerator);
    return 0;
}

int ModifyFrameMan::start()
{
    return 0;
}

void ModifyFrameMan::addOneInput(unsigned long long id, unsigned long long cameraId, const ParamConfig& paramConfig, int userParam1)
{
    {
        std::lock_guard<std::mutex> lck(lockThreadParam);

        if (mulStreamInfo.find(id) != mulStreamInfo.end())
        {
            LOG(WARNING) << "ModifyFrameMan::addOneInput, mulStreamInfo already existings " << id;
            return;
        }
        OneModifyThreadParam* threadParam = new OneModifyThreadParam;
        if (threadParam == nullptr)
        {
            return;
        }
        mulStreamInfo[id] = threadParam;
    }

    LOG(INFO) << "ModifyFrameMan::addOneInput taskId " << id << " cameraId " << cameraId;
    if (delegateStreamMan)
        delegateStreamMan->addOneInput(id, cameraId, paramConfig, userParam1);
    if (decodeMan)
        decodeMan->addOneInput(id, cameraId, paramConfig, userParam1);
    if (encodeMan)
        encodeMan->addOneInput(id, cameraId, paramConfig, userParam1);
}

int ModifyFrameMan::delOneInput(unsigned long long id)
{
    LOG(INFO) << "ModifyFrameMan::delOneInput " << id;
    if (delegateStreamMan)
        delegateStreamMan->delOneInput(id);
    if (decodeMan)
        decodeMan->delOneInput(id);
    if (encodeMan)
        encodeMan->delOneInput(id);

    {
        std::lock_guard<std::mutex> lck(lockThreadParam);

        auto find = mulStreamInfo.find(id);
        if (find != mulStreamInfo.end())
        {
            if (find->second != nullptr)
            {
                delete find->second;
            }
            mulStreamInfo.erase(find);
        }
        else
            LOG(ERROR) << "not find mulStreamInfo " << id;
    }
    return 0;
}

//	收到媒体帧时的回调函数，由调用方实现。
//	返回	:	待处理的帧的数量。调用方根据该返回值来判断当前的负载。
//				>	0		-	待处理的帧的数量
//				-1			-	VpFrameHandler没有处理到该帧
//				-2			-	异常错误
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
//				frameType	-	帧类型
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				pts			-	pts
//				dts			-	dts
//				timeStamp	-	接收网络帧时的timestamp
//				offset		-	当前的偏移，-1代表无效
//				data		-	编码数据，如h264
int ModifyFrameMan::onFrame(unsigned long long id, void* userData,
    VpFrameType frameType, long long pts, long long dts, long long timeStamp, long long offset, int quality, VpDataSmartPointer* data)
{
    if (data == NULL || data->getData() == NULL || data->getDataLen() == 0)
    {
        assert(false);
        return -2;
    }

    if (decodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(decodeMan);
        if (handler)
            handler->onFrame(id, userData, frameType, pts, dts, timeStamp, offset, quality, data);
    }
    return 0;
}

//	媒体描述
//	返回	:	无
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userData	-	用户自定义数据,在StreamInput::addOneInput时设置。
//				mediaType	-	媒体类型
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				fps			-	每秒钟的帧率
//				timeBase	-	时间基
//				bitRate		-	码率，单位kbit
void ModifyFrameMan::onMediaDescribe(unsigned long long id, void* userData, VpMediaType mediaType, int width, int height, int fps, VpMediaTimebase timebase, int bitRate, int compensateSendDescribe)
{
    if (delegateStreamMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(delegateStreamMan);
        if (handler)
            handler->onMediaDescribe(id, userData, mediaType, width, height, fps, timebase, bitRate, 1); // VpFrameTypeReconnect can't be sent by MediaRecorderMan::onMediaDescribe, because it can't gurantee the message order, VpFrameTypeReconnect is sent by MediaRecorderMan::onFrame instead . 
        else
            LOG(ERROR) << "failed";
    }
    if (decodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(decodeMan);
        if (handler)
            handler->onMediaDescribe(id, userData, mediaType, width, height, fps, timebase, bitRate, compensateSendDescribe);
        else
            LOG(ERROR) << "failed";
    }
    if (encodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(encodeMan);
        if (handler)
            handler->onMediaDescribe(id, userData, mediaType, width, height, fps, timebase, bitRate, 1);
        else
            LOG(ERROR) << "failed";
    }
}

void ModifyFrameMan::onClose(unsigned long long id, enum VpCloseReason reason)
{
    if (delegateStreamMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(delegateStreamMan);
        if (handler)
            handler->onClose(id, reason);
        else
            LOG(ERROR) << "failed";
    }
    if (decodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(decodeMan);
        if (handler)
            handler->onClose(id, reason);
        else
            LOG(ERROR) << "failed";
    }
    if (encodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(encodeMan);
        if (handler)
            handler->onClose(id, reason);
        else
            LOG(ERROR) << "failed";
    }
}

void ModifyFrameMan::onConnect(unsigned long long id)
{
    if (delegateStreamMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(delegateStreamMan);
        if (handler)
            handler->onConnect(id);
        else
            LOG(ERROR) << "failed";
    }
    if (decodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(decodeMan);
        if (handler)
            handler->onConnect(id);
        else
            LOG(ERROR) << "failed";
    }
    if (encodeMan)
    {
        VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(encodeMan);
        if (handler)
            handler->onConnect(id);
        else
            LOG(ERROR) << "failed";
    }
}

// ---------------- VpRawBitmapHandler实现的虚函数

//	初始化
  //	返回	:	0			-	成功
  //				其它		-	失败
  //	参数	:	无
int ModifyFrameMan::init()
{
    return 0;
}

class ModifyFrameCbDllInternalData
{
public:
    ModifyFrameCbDllInternalData()
    {
        frameType = VpFrameTypeNone;
        pts = dts = 0;
        timeStamp = 0;
        data = nullptr;
        modifyFrameMan = nullptr;
        lastFrameReconnect = false;
    }

    ModifyFrameMan* modifyFrameMan;
    VpFrameType frameType;
    long long pts;
    long long dts;
    long long timeStamp;
    VpDataSmartPointer* data;
    bool lastFrameReconnect;

};

//	收到原始像素帧,收到解码帧
//	返回	:	无
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userParam1	-	用户自定义参数1，与流id绑定
//				bmpType		-	帧的颜色空间
//				width		-	帧宽，像素单位
//				height		-	帧高，像素单位
//				timeBase	-	时间基
//				pts			-	pts
//				dts			-	dts
//				timestamp	-	网络收帧时的timestamp.
//				data		-	原始像素数据，如bgr24
int ModifyFrameMan::onFrame(unsigned long long id, void* userData, VpBmpType bmpType, VpFrameType frameType, int width, int height, int fps, VpMediaTimebase timeBase, long long pts, long long dts, long long timestamp, VpDataSmartPointer* data)
{
    if (bmpType == VpBmpTypeReconnect)
    {
        std::lock_guard<std::mutex> lck(lockThreadParam);

        auto find = mulStreamInfo.find(id); // because modifyFramePushSimple doesn't care about the VpBmpTypeReconnect, so the VpBmpTypeReconnect is cache in mulStreamInfo to cover up the VpBmpTypeReconnect
        if (find != mulStreamInfo.end())
        {
            if (find->second != nullptr)
            {
                find->second->lastFrameReconnect = true;
            }
        }
    }
    else if (bmpType == VpBmpTypeBgr24)
    {
        bool lastFrameReconnect = false;
        {
            std::lock_guard<std::mutex> lck(lockThreadParam);

            auto find = mulStreamInfo.find(id);
            if (find != mulStreamInfo.end())
            {
                if (find->second != nullptr)
                {
                    if (find->second->lastFrameReconnect)
                    {
                        lastFrameReconnect = true;
                        find->second->lastFrameReconnect = false;
                    }
                    /*
                    auto deposite = find->second->listDeposite;
                    
                    if (deposite > 0)
                    {
                        --find->second->listDeposite;
                        LOG(WARNING) << "list deposite . streamId " << id << " " << find->second->listDeposite;
                        return 0;
                    }
                    */
                }
            }
        }

        ModifyFrameCbDllInternalData* dllInternalData = new ModifyFrameCbDllInternalData;
        if (dllInternalData == nullptr)
            return -1;

        dllInternalData->modifyFrameMan = this;
        dllInternalData->data = data;
        dllInternalData->dts = dts;
        dllInternalData->pts = pts;
        dllInternalData->frameType = frameType;
        dllInternalData->timeStamp = timestamp;
        dllInternalData->lastFrameReconnect = lastFrameReconnect;

        data->refer();
        unsigned char** planes = (unsigned char**)(data->getData());
        unsigned char* bmpData = planes[0];
        unsigned int bmpDataLen = width * height * 3;
        LOG(INFO) << "pts dts . ready to modifyFramePushSimple id " << id << " width " << width << " height " << height << " pts " << pts << " " << dts;
        int ret = ModifyFrameDllWrapper::makeInstance()->modifyFramePushSimple(id, fps, FRAME_TYPE_BGR24, nullptr, width, height, pts, bmpData, bmpDataLen, dllInternalData);
        if (ret >= 0)
        {
            std::lock_guard<std::mutex> lck(lockThreadParam);

            auto find = mulStreamInfo.find(id);
            if (find != mulStreamInfo.end())
            {
                if (find->second != nullptr)
                {
                    find->second->listDeposite = ret;
                }
            }
        }
    }

    return 0;
}

//	判断当前是否需要解码原始像素帧。具体对象可根据配置返回是否需要解码。
//	返回	:	true		-	需要解码
//				false		-	不需要解码
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				userParam1	-	用户自定义参数1，与流id绑定
//				frameType	-	帧类型，是否为I帧
//				pts			-	当前帧的pts
//				dts			-	当前帧的dts
bool ModifyFrameMan::needFrame(unsigned long long id, void* userData, VpFrameType frameType, VpMediaTimebase timebase, long long pts, long long dts)
{
    return true;
}

//	获取大概的分析的时间间隔。
//	返回	:	毫秒为单位的间隔,为0表示所有帧都需要分析（解码）
//	参数	:	无
int ModifyFrameMan::getRoughFreq(unsigned long long id)
{
    return 0;
}

//	分析时处理BITMAP数据是否只读
//	返回	:	true		-	只读
//				false		-	有写操作
bool ModifyFrameMan::isReadOnly()
{
    return false;
}

//	需要解码的原始像素帧的类型
//	返回	:	VpBmpType
//	参数	:	无
VpBmpType ModifyFrameMan::getBitmapType(unsigned long long id)
{
    return VpBmpTypeBgr24;
}

//	流控制通知，如快进、定位、暂停等
//	返回	:	无
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
//				what		-	类型
void ModifyFrameMan::onStreamControl(unsigned long long id, StreamControlNotify what)
{

}

//	释放某道流的所有缓冲数据
//	返回	:	无
//	参数	:	id			-	唯一的流id号，不同的媒体流有不同的id号。
void ModifyFrameMan::releaseAllBuffer(unsigned long long id)
{

}

// ---------------

    // ModifyFrameDll.h画完框后的回调函数
    //  图像处理完后的回调
    //	返回	:	当前没用到，返回为0即可。
    //	参数	:	handle              -   返回的句柄
    //              id                  -   流id号
    //              internal            -   内部数据 
int ModifyFrameMan::modifyFrameDone(frameData data)
{
    auto startTime = gettimeofday();

    ModifyFrameCbDllInternalData* dllInternalData = (ModifyFrameCbDllInternalData*)data.m_internal;
    if (dllInternalData == nullptr)
    {
        LOG(ERROR) << "dllInternalData is nullptr";
        return 0;
    }

    if (dllInternalData->modifyFrameMan == nullptr)
    {
        LOG(ERROR) << "dllInternalData->modifyFrameMan is nullptr";
        return 0;
    }
    
    auto encodeMan = dllInternalData->modifyFrameMan->encodeMan;
    VpFrameHandler* handler = dynamic_cast<VpFrameHandler*>(encodeMan);
    if (handler == nullptr)
    {
        LOG(ERROR) << "delegateStreamMan is nullptr";
        return 0;
    }

    if (dllInternalData->lastFrameReconnect)
    {
        handler->onFrame(data.m_id, nullptr, VpFrameTypeReconnect, dllInternalData->pts, dllInternalData->dts, dllInternalData->timeStamp, 0, 100, dllInternalData->data);
    }    

    handler->onFrame(data.m_id, nullptr, dllInternalData->frameType, dllInternalData->pts, dllInternalData->dts, dllInternalData->timeStamp, 0, 100, dllInternalData->data);

    LOG(INFO) << "ModifyFrameMan::modifyFrameDone " << dllInternalData->pts << " " << dllInternalData->dts << " " << (unsigned long long) dllInternalData->data;    

    dllInternalData->data->defer();
    delete dllInternalData;
    dllInternalData = nullptr;
 
    auto endTime = gettimeofday();
    LOG(INFO) << "ModifyFrameMan::modifyFrameDone second consume " << endTime - startTime;

    return 0;
}