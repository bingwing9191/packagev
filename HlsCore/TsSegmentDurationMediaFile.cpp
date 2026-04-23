#include "glog/logging.h" 
#include "./TsSegmentDurationMediaFile.h"
#include "../Common/Utility.h"
#include <assert.h>
#include <limits.h>
#include <map>
#include <list>
#include <set>
#include <time.h>

#define MAX_SINGLE_SIZE		(1024 * 1024 * 500)

TsSegmentDurationMediaFile::TsSegmentDurationMediaFile()
{
	fileAppend = nullptr;
	fileAppendFileSize = 0;
}

TsSegmentDurationMediaFile::~TsSegmentDurationMediaFile()
{
	relaseResource(true);
}

void TsSegmentDurationMediaFile::relaseResource(bool handleTheRemaining)
{
	// suchuhui note : ignore handleTheRemaining, need to appendToFile ?
	if (fileAppend)
	{
		fclose(fileAppend);
		fileAppend = NULL;
	}

	fileAppendFileSize = 0;
}

int TsSegmentDurationMediaFile::init(HlsId id, const std::string& base)
{
	hlsId = id;
	filePathBase = base;
	return 0;
}

int TsSegmentDurationMediaFile::recreateRecordFile(bool handleTheRemaining, std::string* resNewPath)
{
	if (resNewPath)
		resNewPath->clear();

	if (filePathBase.empty())
	{
		LOG(ERROR) << "filePathBase is empty";
		return -1;
	}	
	if (hlsId.empty())
	{
		LOG(ERROR) << "zero hlsId ";
		return -1;
	}

	relaseResource(handleTheRemaining);
	std::string videoRecordPath;
	if (createRecordDayDir(filePathBase, videoRecordPath) != 0)
	{
		LOG(ERROR) << "createRecordDayDir failed " << filePathBase;
		return -1;
	}
	if (createRecordHlsIdBucketDir(videoRecordPath, hlsId, videoRecordPath) != 0)
	{
		LOG(ERROR) << "createRecordHlsIdBucketDir failed " << videoRecordPath << " " << hlsId;
		return -1;
	}

	char name[256];
    auto now = gettimeofday();

	for (int i = 0; i < 100; ++i)
	{
		sprintf(name, "%s_%lld_0.ts", hlsId.c_str(), now);	// streamId_monitorId_starttime_endtime.

		std::string filePath = videoRecordPath;
		filePath += OsLayer::getPathSlash();
		filePath += name;

		if ((fileAppend = fopen(filePath.c_str(), "ab+")) != NULL) { // there is a small chanace that center assign the same task with the same stream id into two processes and they create the same file at the same time.
			LOG(INFO) << " created file " << filePath.c_str();

			if (resNewPath)
				*resNewPath = filePath;
			filePathDebug = filePath;
			return 0;
		}
		else
		{
			LOG(ERROR) << "can't create file " << filePath.c_str();
			now++;
		}
	}

	return -1;
}

int TsSegmentDurationMediaFile::createRecordDayDir(const std::string filePathBase, std::string &newPath)
{
    // get the correct directory path because the user could input the path with "/etc/videoRecord/" or "/etc/videoRecord"
    newPath = filePathBase;

    std::string dash = OsLayer::getSupportPathSlash();
    std::set<char> allDash;

    for (int i = 0; i < dash.size(); ++i)
    {
        allDash.insert(dash[i]);
    }

    int found = -1;
    for (int i = newPath.size() - 1; i >= 0; --i)
    {
        char c = newPath[i];
        if (allDash.find(c) != allDash.end())
        {
            found = i;
            break;
        }
    }

    if (found == -1)
    {
        LOG(ERROR) << dash << " not found " << filePathBase.c_str();
        return -1;
    }

    if (found + 1 >= newPath.size())
    {

    }
    else
    {
        newPath += OsLayer::getPathSlash();
    }

    // make day directory in the path . 
    char num[32];
    OsLayer::LocalTime localTime = OsLayer::getLocalTime();
    sprintf(num, "%04d%02d%02d", localTime.year, localTime.month, localTime.day);

    newPath += num;

    int ret = OsLayer::mkdir(newPath);
    if (ret != 0)
    {
        if (errno == EEXIST)
        {
            LOG(INFO) << "folder existing " << newPath.c_str();
        }
        else
        {
            LOG(ERROR) << "failed to create folder " << newPath.c_str() << " errorno " << errno;
            return -1;
        }
    }
    else
    {
        LOG(INFO) << "folder newly created " << newPath.c_str();
    }
    return 0;
}

int TsSegmentDurationMediaFile::createRecordHlsIdBucketDir(const std::string filePathBase, const std::string hlsId, std::string &newPath)
{
	// get the correct directory path because the user could input the path with "/etc/videoRecord/" or "/etc/videoRecord"
	newPath = filePathBase;
	newPath += OsLayer::getPathSlash();

	if (hlsId.length() >= 2)
	{
		newPath += hlsId.substr(hlsId.length() - 2);
	}
	else
	{
		newPath += "all";
	}

	int ret = OsLayer::mkdir(newPath);
	if (ret != 0)
	{
		if (errno == EEXIST)
		{
			LOG(INFO) << "folder existing " << newPath.c_str();
		}
		else
		{
			LOG(ERROR) << "failed to create folder " << newPath.c_str() << " errorno " << errno;
			return -1;
		}
	}
	else
	{
		LOG(INFO) << "folder newly created " << newPath.c_str();
	}
	return 0;
}

//	return	:	0		-	success
//				-1		-	system error .
int TsSegmentDurationMediaFile::appendTsSegment(long long timestamp, int duration, const char *data, int len, std::string &newFilePath, long long &fileStartOffset, long long &fileEndOffset)
{
	newFilePath.clear();
	fileStartOffset = 0;
	fileEndOffset = 0;

	bool recreateFile = false;
	if (fileAppendFileSize >= MAX_SINGLE_SIZE)
	{
		LOG(INFO) << "file too large , split it " << hlsId << " " << fileAppendFileSize;
		recreateFile = true;
	}
	if (fileAppend == nullptr)
	{
		recreateFile = true;
	}

	if (recreateFile)
	{
		if (recreateRecordFile(true, &newFilePath) != 0)
		{
			LOG(ERROR) << "recreateRecordFile failed " << hlsId;
			return -1;
		}
	}

	fileStartOffset = fileAppendFileSize;
	int appendRes = appendToFile(data, len);	// the first frame of the file (when the file offset is zero) must be i-frame, which includes the sps-pps . 
												// the outside caller guarantee that the first frame of the ts segment refered by data and len is i-frame . 
	if (appendRes != 0)
	{
		if (recreateRecordFile(false, &newFilePath) != 0)
		{
			LOG(ERROR) << "recreateRecordFile failed " << hlsId;			
		}
		return -1;
	}
	fileEndOffset = fileAppendFileSize;

	return 0;	
}

int TsSegmentDurationMediaFile::appendToFile(const char* data, int len)
{
	LOG(INFO) << " prepare to write TS, hlsId" << hlsId;

	long long startTime = gettimeofday();

	if (fileAppend == NULL)
		return -1;
	if (data == NULL || len == 0)
		return -1;

	const int EACH_WRITE = 1024 * 1024;
	int remain = len;
	for (; remain > 0;)
	{
		int towrite = remain;
		if (towrite > EACH_WRITE)
			towrite = EACH_WRITE;
		int write = fwrite(data, 1, towrite, fileAppend);
		if (write > 0)
		{
			fileAppendFileSize += write;
#ifdef PIXEL_HLS
			tsItemInfo.setNewFrameOffset(fileAppendFileSize);
#endif
		}
		if (write != towrite)
		{
			// suchuhui note : the file size is not accurate now mainly because of the network , re-get it to refresh the file size.
			LOG(ERROR) << "fwrite error " << filePathDebug << " " << write << " " << towrite;
			return -1;
		}

		data += write;
		remain -= write;
	}

	long long endTime = gettimeofday();
	if (endTime - startTime >= 300)
	{
		LOG(WARNING) << " write file consume " << endTime - startTime << " " << len;
	}

	return 0;
}

int TsSegmentDurationMediaFile::readFile(const std::string& path, unsigned long long offset, unsigned long long size, std::string& data)
{
	data.clear();

	FILE* fd = nullptr;
	fd = fopen(path.c_str(), "rb");
	if (fd == nullptr)
	{
		LOG(WARNING) << "fopen failed " << path;
		return -1;
	}

	if (fseek(fd, offset, SEEK_SET) != 0)
	{
		LOG(WARNING) << "_fseeki64 failed " << path << " " << offset;
		fclose(fd);
		return -1;
	}

	int bufferLen = 1024 * 1024;
	char *buffer = new char[bufferLen];
	unsigned long long remain = size;
	for (;;)
	{
		int toread = 0;
		if (remain > bufferLen)
		{
			toread = bufferLen;
		}
		else
			toread = remain;

		int read = fread(buffer, 1, toread, fd);
		if (read > 0)
		{
			data.append(buffer, read);
			remain -= (unsigned long long)read;
		}
		else
		{
			LOG(WARNING) << "fread return zero " << read << " path " << path << " " << offset << " " << size;
			break;
		}

		if (remain == 0)
			break;
	}
	delete buffer;
	buffer = nullptr;

	fclose(fd);
	if (remain == 0)
		return 0;
	else
	{
		return -1;
	}
}
