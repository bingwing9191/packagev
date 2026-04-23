#include "glog/logging.h" 
#include "Utility.h"
#include <string>
#include <algorithm>  
#include <set>
#include "OsLayer/OsLayer.h"

enum AVCodecID convertCodecType(VpMediaType mediaType)
{
	AVCodecID codeId = AV_CODEC_ID_NONE;
	if (mediaType == VpMediaTypeH264)
		codeId = AV_CODEC_ID_H264;
	else if (mediaType == VpMediaTypeH265)
		codeId = AV_CODEC_ID_H265;

	return codeId;
}

std::string getWorkPath()
{
    std::string path = OsLayer::getProcessFullPath();

    char c = OsLayer::getPathSlash();

    auto found = path.rfind(c);
    if (found != std::string::npos)
    {
        return path.substr(0, found);
    }
    else
        return "";
}

std::string extractFolderFromFullFile(const std::string& fullPath)
{
    std::string dash = OsLayer::getSupportPathSlash();
    std::set<char> allDash;

    for (int i = 0; i < dash.size(); ++i)
    {
        allDash.insert(dash[i]);
    }

    int found = -1;
    for (int i = fullPath.size() - 1; i >= 0; --i)
    {
        char c = fullPath[i];
        if (allDash.find(c) != allDash.end())
        {
            found = i;
            break;
        }
    }

    std::string res;
    if (found != -1)
    {
        res.assign(fullPath.c_str(), found);
    }
    else
    {
        res = fullPath;
    }

    return res;
}

long long gettimeofday()
{
    return OsLayer::gettimeofday();
}

bool fixDamagedTimestamp(long long &ts)
{
	if (ts < -10000000)
    {
        ts = 0;
        return true;
    }
    else
        return false;
}

bool compareNoCase(const std::string& str1, const std::string& str2)
{
	std::string one = str1;
	std::string two = str2;

	std::transform(one.begin(), one.end(), one.begin(), tolower);
	std::transform(two.begin(), two.end(), two.begin(), tolower);

	if (one == two)
		return true;
	else
		return false;
}

int seperateString(const std::string& str, const std::string& sep, std::vector<std::string>& vec)
{
	vec.clear();

	size_t start = 0;
	for (; start < str.size();)
	{
		auto found = str.find(sep, start);
		if (found == std::string::npos)
		{
			found = str.size();
		}

		if (found > start)
		{
			std::string one = str.substr(start, found - start);
			vec.push_back(one);
		}
		start = found + 1;
	}

	return vec.size();
}

AutoLockRw::AutoLockRw(OsLayer::THREAD_READ_WRITE_LOCK* lk, bool rd)
{
    lock = lk;
    read = rd;

    if (lock)
    {
        if (read)
        {
            OsLayer::readWriteLockLockRead(lk);
        }
        else
        {
            OsLayer::readWriteLockLockWrite(lk);
        }
    }
}

AutoLockRw::~AutoLockRw()
{
    if (lock)
    {
        if (read)
        {
            OsLayer::readWriteLockUnlockRead(lock);
        }
        else
        {
            OsLayer::readWriteLockUnlockWrite(lock);
        }
    }
}