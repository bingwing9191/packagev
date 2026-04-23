#include "glog/logging.h"
#include "./fileVideoInput.h"
#include "../../../Common/Utility.h"
#include <fstream>
#include <stdio.h>
#include <stdlib.h>

fileVideoInput::fileVideoInput()
{
	frameCb_ = nullptr;
	userData_ = nullptr;
}

fileVideoInput::~fileVideoInput()
{

}

int fileVideoInput::init(externalVideoInputFrameCb frameCb, void* userData, int* psWriteFile)
{	
	frameCb_ = frameCb;
	userData_ = userData;
	return 0;
}

void fileVideoInput::setCallback(externalVideoInputFrameCb frameCb, void* userData)
{
	frameCb_ = frameCb;
	userData_ = userData;
}

long long fileVideoInput::openStream(const std::string &deviceId, int sub, std::string &resStreamId)
{
	LOG(INFO) << "fileVideoInput::openStream " << deviceId;

	std::lock_guard<std::mutex> lock(mutex_);

	FviStreamInfo *info = new FviStreamInfo();
	info->deviceId_ = deviceId;
	info->active_ = true;
	info->frameCb_ = frameCb_;
	info->frameCbUser_ = userData_;
	info->thread_ = new std::thread(&fileVideoInput::readFileAndCallback, info);
	streams_[deviceId] = info;
	return (long long)info;
}

// resStreamId is not in use.
int fileVideoInput::closeStream(long long streamId)
{
	FviStreamInfo *info = (FviStreamInfo*) streamId;
	std::lock_guard<std::mutex> lock(mutex_);
	if (info)
	{
		std::string vid = info->deviceId_;

		info->active_ = false;
		if (info->thread_->joinable())
		{
			info->thread_->join();
		}
		delete info->thread_;
		delete info;

		auto found = streams_.find(vid);
		if (found != streams_.end())
		{
			streams_.erase(found);
		}

		return 0;
	}
	return -1;
}

void fileVideoInput::close()
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &pair : streams_)
	{
		closeStream((long long)(pair.second));
	}
	streams_.clear();
}

void fileVideoInput::readFileAndCallback(FviStreamInfo *info)
{
	const size_t CHUNK_SIZE = 20 * 1024;		  // 20KB
	const std::chrono::milliseconds INTERVAL(40); // 40 milliseconds
	std::string fileName = info->deviceId_;

	std::ifstream file(fileName, std::ios::binary);
	if (!file)
	{
		LOG(ERROR) << "Failed to open file: " << fileName ;
		return;
	}
	else 
		LOG(INFO) << "fileVideoInput, file's opened " << fileName;

	file.seekg(0, std::ios::end);
	size_t fileSize = file.tellg();
	file.seekg(0, std::ios::beg);

	LOG(INFO) << "fileVideoInput, file's size " << fileName << " size " << fileSize;

	if (fileSize <= 0)
	{
		LOG(ERROR) << "File size is zero or negative: " << fileName ;
		return;
	}

	char *buffer = new char[CHUNK_SIZE];
	if (!buffer)
	{
		LOG(ERROR) << "Failed to allocate memory" ;
		return;
	}

	while (fileSize > 0)
	{
		{
			if (!info->active_)
			{
				break;
			}
		}

		size_t bytesToRead = (fileSize < CHUNK_SIZE) ? fileSize : CHUNK_SIZE;
		file.read(buffer, bytesToRead);
		size_t bytesRead = file.gcount();
		if (bytesRead <= 0)
		{
			LOG(ERROR) << "Failed to read from file: " << fileName ;
			break;
		}

		info->frameCb_(nullptr, info->deviceId_.c_str(), 1, reinterpret_cast<unsigned char *>(buffer), bytesRead, info->frameCbUser_);

		fileSize -= bytesRead;
		std::this_thread::sleep_for(INTERVAL);
	}

	delete[] buffer;
}