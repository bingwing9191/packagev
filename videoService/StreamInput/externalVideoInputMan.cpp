#include "glog/logging.h"
#include "./externalVideoInputMan.h"
#include <unistd.h>
#include <stdio.h>

externalVideoInputMan::externalVideoInputMan()
{
	_externalVideoInput = nullptr;
	_psWriteFile = 0;
}

externalVideoInputMan::~externalVideoInputMan()
{
	if (_externalVideoInput)
	{
		_externalVideoInput->close();
		delete _externalVideoInput;
		_externalVideoInput = nullptr;
	}
}

int externalVideoInputMan::init()
{
	int ret = -1;
	if (access("fileVideoInput", F_OK) == 0)
	{
		_externalVideoInput = new fileVideoInput;
		LOG(WARNING) << "using fileVideoInput, sinoVideoInput is disable";
	}
	else
		_externalVideoInput = new sinoVideoInput;
	if (_externalVideoInput)
	{
		ret = _externalVideoInput->init(nullptr, nullptr, &_psWriteFile);
		_externalVideoInput->setCallback(externalVideoInputMan::frameCallback, this);
	}

	return ret;
}

int externalVideoInputMan::openStream(const std::string &deviceId, int sub)
{
	if (_externalVideoInput == nullptr)
		return -1;

	std::string resStreamId;
	long long ret = _externalVideoInput->openStream(deviceId, sub, resStreamId);
	if (ret > 0)
	{
		std::lock_guard<std::mutex> lk(_commonLock);

		externalVideoInputManItem item;
		item.sinoStreamId = ret;
		_devicesFrame[deviceId] = item;

		LOG(INFO) << "externalVideoInputMan stream count " << _devicesFrame.size() << " " << ret;

		return 0; // success
	}
	else 
		return -1; // fail
}

int externalVideoInputMan::isStreamOpen(const std::string &deviceId, int sub)
{
	if (_externalVideoInput == nullptr)
		return -1;

	std::lock_guard<std::mutex> lk(_commonLock);

	auto found = _devicesFrame.find(deviceId);
	if (found == _devicesFrame.end())
	{
		return 0;
	}
	else
	{
		return 1;
	}
}

int externalVideoInputMan::closeStream(const std::string &deviceId, int sub)
{
	std::string resStreamId;
	if (_externalVideoInput == nullptr)
		return -1;	

	long long sinoStreamId = 0;
	{
		std::lock_guard<std::mutex> lk(_commonLock);

		auto found = _devicesFrame.find(deviceId);
		if (found == _devicesFrame.end())
		{
			LOG(WARNING) << "not found device " << deviceId;
			return -1;
		}
		sinoStreamId = found->second.sinoStreamId;

		if (found->second.file)
		{
			fclose(found->second.file);
			found->second.file = nullptr;
		}
		_devicesFrame.erase(found);

		LOG(INFO) << "externalVideoInputMan stream count " << _devicesFrame.size() << " " << sinoStreamId;
	}

	int ret = -1;
	if (sinoStreamId > 0)
	{
		ret = _externalVideoInput->closeStream(sinoStreamId);
	}
	else
	{
		LOG(ERROR) << "streamId is zero " << deviceId << " " << sinoStreamId;
	}

	return ret;
}

int externalVideoInputMan::takeFrame(const std::string &deviceId, int len, std::string *frame)
{
	frame->clear();

	std::lock_guard<std::mutex> lk(_commonLock);

	auto found = _devicesFrame.find(deviceId);
	if (found == _devicesFrame.end())
	{
		LOG(WARNING) << "not found device " << deviceId;
		return -1;
	}

	if (found->second.hasPsHeader == 0)
	{
		int header = found->second.psHeaderLocate.findHeader(found->second.data);
		if (header == -1)
		{
			if (found->second.data.size() > (1024 * 1024 * 1 + 1024 * 1024 / 2))
			{
				// no sps found, give it up , let the ffmpeg probe it.
				header = 0;
				LOG(WARNING) << "no found ps header aftere finding 1.5M data . give it up " << deviceId;
			}
			else
			{
				// LOG(WARNING) << "no header . " << deviceId << " header offset " << header << " total receive " << found->second.data.size();
				return 0;
			}
		}

		LOG(INFO) << "found ps header " << deviceId << " header offset " << header;
		found->second.offset = header;
		found->second.hasPsHeader = 1;
	}

	size_t maxLen = 0;
	size_t toRead = found->second.data.size() - found->second.offset;
	if ((size_t)len >= toRead)
	{
		maxLen = toRead;
	}
	else
		maxLen = (size_t)len;

	if (maxLen == 0)
		return 0;

	*frame = found->second.data.substr(found->second.offset, maxLen);

	found->second.offset += maxLen;
	if (found->second.offset >= found->second.data.size())
	{
		found->second.data.clear();
		found->second.offset = 0;
	}

	return 0;
}

int gtotal = 0;

void externalVideoInputMan::frameCallback(const char *streamId, const char *deviceId, int subStream, const unsigned char *data, int len, void *userData)
{
	externalVideoInputMan *me = (externalVideoInputMan *)userData;
	if (me == nullptr)
	{
		LOG(ERROR) << "nullptr ";
		return;
	}
	if (deviceId == nullptr)
		return;

	std::lock_guard<std::mutex> lk(me->_commonLock);

	auto found = me->_devicesFrame.find(deviceId);
	if (found == me->_devicesFrame.end())
	{
		LOG(WARNING) << "not found device " << deviceId;
		return;
	}

	gtotal += len;
	int hasDataCount = 0;
	long long totalData = 0;
	if (gtotal > 1024 * 1024 * 30)
	{
		gtotal = 0;
		for (auto i = me->_devicesFrame.begin(); i != me->_devicesFrame.end(); ++i)
		{
			if (i->second.data.size() > 0)
			{
				hasDataCount++;
				totalData += i->second.data.size();

				if (i->second.data.size() > 1024 * 1024 * 5)
				{
					LOG(WARNING) << " externalVideoInputMan caching too much data " << i->first << " " << i->second.data.size();
				}
			}
		}

		LOG(INFO) << "statistic . hasDataCount " << hasDataCount << " totalData " << totalData << " map size " << me->_devicesFrame.size();
	}

	found->second.data.append((const char *)data, len);
	found->second.totalFrameLen += len;

	if (me->_psWriteFile > 0)
	{
		if (found->second.file == nullptr)
		{
			std::string path = "./";
			path += deviceId;
			path += ".ps";
			found->second.file = fopen(path.c_str(), "ab+");
		}

		if (found->second.file)
		{
			fwrite(data, 1, len, found->second.file);
		}
	}
}

int externalVideoInputMan::getTotalFrameLen(const std::string &deviceId, long long *len)
{
	*len = 0;

	std::lock_guard<std::mutex> lk(_commonLock);

	auto found = _devicesFrame.find(deviceId);
	if (found == _devicesFrame.end())
	{
		LOG(WARNING) << "not found device " << deviceId;
		return -1;
	}

	*len = found->second.totalFrameLen;
	return 0;
}

int externalVideoInputMan::clearFrame(const std::string &deviceId)
{
	std::lock_guard<std::mutex> lk(_commonLock);

	auto found = _devicesFrame.find(deviceId);
	if (found == _devicesFrame.end())
	{
		LOG(WARNING) << "not found device " << deviceId;
		return -1;
	}

	found->second.totalFrameLen = 0;
	return 0;
}