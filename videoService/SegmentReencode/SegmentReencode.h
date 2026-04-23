#pragma once
#include <string>
#include <vector>
#include <list>

struct AVPacket;
struct AVCodecContext;
struct AVCodec;

class SegmentReencode
{
public:
	SegmentReencode();

	~SegmentReencode();

	int reencode(const std::string& debugId, const std::string &segment, std::string *res);

private:
	int extractFramesFromSegment(const std::string& debugId, const std::string &segment, std::list<std::vector<AVPacket *>> *frames, AVCodecContext **codecContext, AVCodec **resCodec, int *resFps, int *resWidth, int *resHeight, int *resTimebaseDen, int *resTimebaseNum);

	static int readDataCallback(void *opaque, unsigned char *buffer, int len);
};
