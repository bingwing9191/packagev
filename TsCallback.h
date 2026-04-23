#pragma once

#include <string>
#include "CommonType.h"

enum TscbType {
	TscbTypeNone = 0,			//	δ֪
	TscbTypeIFrame = 1,			//	I֡
	TscbTypeCommonFrame = 2,	//	��ͨ֡
	TscbTypeReconnect = 10,		//	��Ƶ����������������
};

enum PROTOCOL_HLS_TYPE
{
	PROTOCOL_HLS_TYPE_NONE = 0,
	PROTOCOL_HLS_TYPE_LIVE = 1,
	PROTOCOL_HLS_TYPE_RECORD = 2,
};

class TsCallback
{
public:
	virtual ~TsCallback() {};

	// ------------- functions related to ts item info 

	virtual void setFilePathBase(const std::string& filePathBase) = 0;

	// will determine the size of each ts segment stored in database.
	virtual void setTsSegmentMaxSizeDb(int size) = 0;

	// videoEncode	:	0	-	unknown, 1	-	h264,	2	-	h265
	virtual int setMediaDescription(HlsId id, int tbNum, int tbDen, int fps, int videoEncode) = 0;

	// --------------

	//	params	:	forceGenerateLargeSegment	-	probably the stream disconnect . must reset the decoder .
	virtual void onNewTs(HlsId id, long long timestamp, long long startDts, long long startPts, bool forceGenerateLargeSegment, int duration, const char *data, int len) = 0;

	//				hlsType			-	most TsCallback don't need this param.
	virtual int addOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id) = 0;

	virtual int delOneInput(PROTOCOL_HLS_TYPE hlsType, HlsId id) = 0;
};
