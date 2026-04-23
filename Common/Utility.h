#pragma once

#include "../videoService/StreamInput.h"
#include <string>
#include <vector>
#include "OsLayer/OsLayer.h"

extern "C"
{
#include <libavcodec/avcodec.h>
}

enum AVCodecID convertCodecType(VpMediaType mediaType);

std::string getWorkPath();

std::string extractFolderFromFullFile(const std::string& fullPath);

long long gettimeofday();

bool fixDamagedTimestamp(long long &ts);

bool compareNoCase(const std::string& str1, const std::string& str2);

int seperateString(const std::string& str, const std::string& sep, std::vector<std::string>& vec);

class AutoLockRw
{
public:
    AutoLockRw(OsLayer::THREAD_READ_WRITE_LOCK* lk, bool rd = true);

    ~AutoLockRw();

private:
    OsLayer::THREAD_READ_WRITE_LOCK* lock;
    bool read;
};
