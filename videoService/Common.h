#pragma once

/*
#define TASK_TYPE_STORE         1
#define	TASK_TYPE_ANALYSE		2
#define	TASK_TYPE_ANALYSE_STROE	3
#define	TASK_TYPE_EXAM_CAMERA	4
*/



enum PIXEL_SERVICE_TYPE
{
	PIXEL_SERVICE_TYPE_XANXI,
	PIXEL_SERVICE_TYPE_XUNKAO
};

const PIXEL_SERVICE_TYPE globalServiceType = PIXEL_SERVICE_TYPE_XUNKAO;

#define PIXEL_ANALYSE

//#define MAIN_CENTER_DISPATCH
//#define MAIN_HWND_PLAYER
#define MAIN_TEST

#define PIXEL_HLS

enum StreamExtraInfoType
{
	StreamExtraInfoTypeCommon		=	0,		// common type , just need to record in NAS
	StreamExtraInfoTypeRealAnalyse	=	1,		// need to analyse in real time
};

class StreamExtraInfo 
{
public:
	StreamExtraInfo(enum StreamExtraInfoType type)
	{
		streamType = type;
	}

	bool needAnalyse()
	{
		if (streamType == StreamExtraInfoTypeRealAnalyse)
			return true;
		else
			return false;
	}

private:
	enum StreamExtraInfoType streamType;
};

class MediaDescriptionItem
{
public:
	MediaDescriptionItem()
	{
		userData = nullptr;
		mediaType = VpMediaTypeNone;
		width = height = fps = 0;
		timebase.den = timebase.num = 0;
		bitRate = 0;
	};

	void* userData;
	VpMediaType mediaType;
	int width;
	int height;
	int fps;
	VpMediaTimebase timebase;
	int bitRate;
};
