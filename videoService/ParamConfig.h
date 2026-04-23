#pragma once

#include <map>
#include "./px_video_sdk.h"

// all config key , non case-sense , the key should be globally unique because all output share the same param config . 
#define PARAM_CONFIG_KEY_PATH									"Path"						// just a folder path, not  including the file name
#define PARAM_CONFIG_KEY_FULL_PATH								"FullPath"					// full path including file name .
#define PARAM_CONFIG_KEY_FRAME_CALL_BACK_FREQUENCY				"FrameCallbackFrequency"	// in milli-second or can specify iframe value. each video stream has different decode frequency.//				frequency			-	ָ��������ٺ���ص�һ�Ρ����Ϊ0��������֡����ص������Ϊiframe����I֡����� suchuhui note : 
#define PARAM_CONFIG_KEY_COLOR_SPACE							"ColoreSpace"				// color space .
#define PARAM_CONFIG_KEY_HLS_ID									"HlsId"						// hls id.		

#define PARAM_CONFIG_VALUE_FRAME_CALL_BACK_FREQUENCY_IFRAME		"IFrame"					// i frame frequency
#define PARAM_CONFIG_VALUE_COLOR_SPACE_BGR24					"Bgr24"						// bgr 24 
#define PARAM_CONFIG_VALUE_COLOR_SPACE_YUV420					"Yuv420"					// yuv 420

class ParamConfig
{
public:
	ParamConfig();

	~ParamConfig();

public:
	// an utility function 
	static int convertStringToVsdkParam(const char* str, PX_VSDK_PARAM** params);

	static bool isStringEqual(const std::string& str1, const std::string& str2);
	
public:
	// state function.
	void initByParamsVector(const PX_VSDK_PARAM params[], int paramsLen);
	
	std::string getValueByKey(const std::string& key, bool valueTolower) const;

	int getValueByKey(const std::string& key, std::string& value, bool valueTolower) const;
	
private:
	std::map<std::string, std::string> configs;

};

