#ifndef PIXEL_VIDEO_SDK_H
#define PIXEL_VIDEO_SDK_H

// video sdk接口函数

enum PX_VSDK_CODEC_TYPE {
	PX_VSDK_CODEC_TYPE_UNKNOWN = 0,
	PX_VSDK_CODEC_TYPE_H264 = 1,
	PX_VSDK_CODEC_TYPE_H265 = 2,
	PX_VSDK_CODEC_TYPE_BGR24 = 3,
	PX_VSDK_CODEC_TYPE_YUV420 = 4,
};

enum PX_VSDK_INPUT_TYPE {
	PX_VSDK_INPUT_TYPE_UNKNOWN = 0,
	PX_VSDK_INPUT_TYPE_FILE = 1,
	PX_VSDK_INPUT_TYPE_NET_RTSP = 2,
	PX_VSDK_INPUT_TYPE_NET_SIP = 3,
};

enum PX_VSDK_OUTPUT_TYPE {
	PX_VSDK_OUTPUT_TYPE_UNKNOWN	= 0,
	PX_VSDK_OUTPUT_TYPE_FILE = 1,
	PX_VSDK_OUTPUT_TYPE_NET_RTSP = 2,
	PX_VSDK_OUTPUT_TYPE_ENCODE_FRAME_CALLBACK = 3,		//	设置对本道流的原始编码（压缩）帧进行捕抓
	PX_VSDK_OUTPUT_TYPE_DECODE_FRAME_CALLBACK = 4,		//	设置对本道流的解码后的帧进行捕抓，默认解码成bgr,如果想解码成其它格式，请通过PX_VSDK_PARAM output_params参数来设置。
	PX_VSDK_OUTPUT_TYPE_TRANSFORM_CALLBACK = 5,			//	设置对本道流的解码后的yuv帧进行捕抓并修改，默认解码成bgr,如果想解码成其它格式，请通过PX_VSDK_PARAM output_params参数来设置。
	PX_VSDK_OUTPUT_TYPE_PLAYER = 10,
};

enum PX_VSDK_CALL_BACK_TYPE {
	PX_VSDK_CALL_BACK_TYPE_UNKNOWN = 0,
	PX_VSDK_CALL_BACK_TYPE_ENCODE_FRAME = 1,			//	获取原始编码（压缩）帧
	PX_VSDK_CALL_BACK_TYPE_DECODE_FRAME = 2,			//	获取解码后的帧
	PX_VSDK_CALL_BACK_TYPE_TRANSFORM = 3,				//	提供对帧数据的修改，如增加姿体框
};

struct PX_VSDK_PARAM 
{
	PX_VSDK_PARAM() 
	{
		key[0] = value[0] = 0; 
	}
	char key[64];
	char value[256];
};


struct PX_VSDK_TIME_BASE {
public:
	int num;	//	such as 1
	int den;	//	such as 90000
};


struct PX_VSDK_MEDIA_DESCRIBE_PARAM {
	PX_VSDK_MEDIA_DESCRIBE_PARAM()
	{
		code_type = PX_VSDK_CODEC_TYPE_UNKNOWN;
		width = height = fps = code_rate = 0;
		timebase.den = timebase.num = 0;
	}
	PX_VSDK_CODEC_TYPE code_type;					//	编码类型
	int width;										//	帧宽度
	int height;										//	帧高度
	int fps;										//	帧率
	int code_rate;									//	码率
	PX_VSDK_TIME_BASE timebase;						//	时间基
};

// 媒体帧数据。结构体中哪些字段有效是取决于帧类型。
//				对于压缩帧（如H264或H265帧），只有只有data0和len0有效。
//				对于RGB数据，只有data0和len0有效
//				对于yuv420，只有data0,data1,data2,len0,len1,len2有效。
struct PX_VSDK_FRAME {
	PX_VSDK_FRAME()
	{
		data0 = data1 = data2 = data3 = data4 = data5 = data6 = data7 = 0;
		len0 = len1 = len2 = len3 = len4 = len5 = len6 = len7 = 0;
	}

	char* data0, *data1, *data2, *data3, *data4, *data5, *data6, *data7;
	int len0, len1, len2, len3, len4, len5, len6, len7;
};

#define PV_VSDK_FREQUENCY_I_FRAME -1

typedef void(*PX_VSDK_MEDIA_FRAME)(int stream_id, PX_VSDK_MEDIA_DESCRIBE_PARAM describe, PX_VSDK_FRAME frame, long long dts, long long pts, long long timestamp, void* user_data);

//	打开并初始化一个sdk句柄
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	out_put_types		-	指定多个输出的类型，如文件，RTSP、FLV、HLS等流分发。如果没有输出，则out_put_types指定空指针即可。如果指定文件输出，则默认为MP4格式输出，如果需要指定其它文件格式，则需要通过px_vsdk_set_output_params来指定。
//				output_type_len		-	out_put_types数组的长度。
//				sdk_handle			-	返回sdk句柄，后面的函数会用到。
int px_vsdk_open(unsigned long long* sdk_handle);

//	设置回调函数。该回调函数在sdk捕获到媒体数据时被调用。
//				该函数必须在px_vsdk_open_stream之前调用。
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄，由px_vsdk_open返回。
//				cb_type				-	回调类型。不同的回调类型对应不同的帧类型，sdk在捕获到不同类型的媒体帧时会调用不同的回调函数。
//				media_frame			-	媒体帧回调函数
int px_vsdk_set_call_back(unsigned long long sdk_handle, PX_VSDK_CALL_BACK_TYPE cb_type, PX_VSDK_MEDIA_FRAME media_frame);

//	增加一道流
//	返回	:	> 0					-	成功，返回流id
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄
//				url					-	url,如rtsp://192.168.0.27:554, file://d:/demo.ts, sip:yjyytsks@gzsdszxjy.xsgzjy.gdjy.cnjy:9902。url必须带有rtsp file sip等前辍，video sdk会根据输入的url的判断出对应的输入类型。
//				output_type			-	指定输出的类型，如文件、rtsp流分发、sip流分发、hls流分发、flv流分发、hwnd播放器等。
//				output_param		-	配置输出流的简单参数,如果输出为文件，则这里可指定输出文件的路径，如果输出为flv分发，则这里可指定服务端口。如果指定输入文件路径，则output_params可以写成"path	e:\VideoRecord\myoutput.mp4"，参数名称和参数值由table键隔开。如果想指定多个参数，可用多个table键隔开，如"path	e:\VideoRecord\myoutput.mp4		mp4format	live"，表示指定的保存路径为e:\VideoRecord\myoutput.mp4，生成的mp4文件支持边下边播。
//				user_data			-	用户自定义数据，回调时传回给用户回调函数
int px_vsdk_open_stream(unsigned long long sdk_handle, const char* url, PX_VSDK_OUTPUT_TYPE output_type, const char* output_params, void* user_data);

//	关闭一道流，并释放相应的资源
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄
//				stream_id			-	流id。由px_vsdk_open_stream或px_vsdk_open_stream_ex返回的流id。
int px_vsdk_close_stream(unsigned long long sdk_handle, int stream_id);

//	增加一道流（高级版本）
//	返回	:	> 0					-	成功，返回流id
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄
//				url					-	url,如rtsp://192.168.0.27:554, file://d:/demo.ts, sip:yjyytsks@gzsdszxjy.xsgzjy.gdjy.cnjy:9902。url必须带有rtsp file sip等前辍，video sdk会根据输入的url的判断出对应的输入类型。调用者也可以设置input_type参数来强制输入类型。
//				input_type			-	强制指定url的对应的输入流的类型。如文件、rtsp流、sip流、hls流、flv流。
//				input_params		-	针对这道输入流而指定的各个参数。如rtsp流，则可设置的参数为"key:protocol" "value:tcp",  "key:netbuffer" "value:2000"。针对sip，则输入参数可能是"key:protocol" "value:tcp",  "key:netbuffer value:2000" , "key:account value:admin" , "key:password   value:waterdrop"。
//				input_param_len		-	input_params的长度
//				output_type			-	指定输出的类型，如文件、rtsp流分发、sip流分发、hls流分发、flv流分发、hwnd播放器等。
//				output_params		-	配置输出流的各项参数，如果指定了output_type的类型为输出文件，并且调用者希望输出的文件为MP4类型，则通过设置参数"key:type"   "value:mp4"来指定输出MP4文件。其它可配置的项如 "key:path" "value:d:\output\video.mp4"指定输出的文件路径和文件名,  "key:split_size" "value:1048576"指定输出文件按1兆来切分, "key:port"   "value:6300" 指定服务的端口（假如输出的流为FLV分发）。
//				output_param_len	-	output_params的长度
//				user_data			-	用户自定义数据，回调时传回给用户回调函数
int px_vsdk_open_stream_ex(unsigned long long sdk_handle, const char* url, PX_VSDK_INPUT_TYPE input_type, const PX_VSDK_PARAM input_params[], int input_param_len, PX_VSDK_OUTPUT_TYPE output_type, const PX_VSDK_PARAM output_params[], int output_param_len, void* user_data);

//	为一道通过px_vsdk_open_stream返回的流添加一种输出流
//				px_vsdk_open_stream只支持一道流只有一种输出，如果调用者想对一道流增加多个输入，可通过本函数实现。
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄
//				stream_id			-	流id,由px_vsdk_open_stream或px_vsdk_open_stream_ex返回的有效id
//				output_type			-	指定输出的类型，如文件、rtsp流分发、sip流分发、hls流分发、flv流分发、hwnd播放器等。
//				output_params		-	配置输出流的各项参数，如果指定了output_type的类型为输出文件，并且调用者希望输出的文件为MP4类型，则通过设置参数"key:type"   "value:mp4"来指定输出MP4文件。其它可配置的项如 "key:path" "value:d:\output\video.mp4"指定输出的文件路径和文件名,  "key:split_size" "value:1048576"指定输出文件按1兆来切分, "key:port"   "value:6300" 指定服务的端口（假如输出的流为FLV分发）。
//				output_param_len	-	output_params的长度			
int px_vsdk_add_output_to_stream(unsigned long long sdk_handle, int stream_id, PX_VSDK_OUTPUT_TYPE output_type, const PX_VSDK_PARAM output_params[], int output_param_len);

//	关闭sdk句柄，释放资源。
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	sdk_handle			-	sdk句柄
int px_vsdk_close(unsigned long long sdk_handle);

//	通过错误码获取错误描述
//	返回	:	> 0					-	成功
//				<= 0				-	失败
//	参数	:	error				-	错误码，由sdk函数返回的数。
//				desc				-	接收错误描述
//				desc_len			-	desc的最大长度
int px_vsdk_get_error_desc(int error, char* desc, int desc_len);

//	设置日志的目录。默认保存在SDK目录下的log目录下。
//	返回	:	无
//	参数	:	path				-	log目录的路径。
void px_vsdk_set_log_path(const char* path);

#endif