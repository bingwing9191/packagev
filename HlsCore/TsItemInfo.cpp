#include "glog/logging.h" 
#include "./TsItemInfo.h"
#include "../Common/Config.h"
#include "../Common/Utility.h"

#ifdef PLATFORM_WINDOWS

#include "./TsItemDbSqlServer.h"
static TsItemDbSqlServer tsItemDbSqlServer;
static TsItemDb* tsItemDb = &tsItemDbSqlServer;

#else

#include "./TsItemDbMysql.h"
static TsItemDbMysql tsItemDbMysql;
static TsItemDb* tsItemDb = &tsItemDbMysql;

#endif

OneTsThreadParam* TsItemInfo::threadParam = NULL;
std::mutex TsItemInfo::lockThreadParam;

TsItemInfo::TsItemInfo()
{
	videoEncode = 0;
}

TsItemInfo::~TsItemInfo()
{
}

int TsItemInfo::initStaticDbAndThread()
{
	Config* config = makeConfigInstance();
	DbConfig dbConfig = config->getDbConifg();

	std::lock_guard<std::mutex> lck(lockThreadParam);
	if (threadParam)
	{
		return 0;
	}

	LOG(INFO) << "prepare to init database " << dbConfig.ip << " " << dbConfig.port << " " << dbConfig.account << " " << dbConfig.password << " " << dbConfig.database; 
	if (tsItemDb->init(dbConfig.ip.c_str(),  dbConfig.port, dbConfig.account.c_str(), dbConfig.password.c_str(), dbConfig.database.c_str()) != 0)
	{
		LOG(WARNING) << "tsItemDb.init failed";	// it's not viewed as fetal failure because tsItemDb has retry mechanism .
												// the logic in MediaRecorderMan::onMediaDescribe will lose a stream if the code in here returns -1, therefor let the db module retry 
	}

	OneTsThreadParam* param = new OneTsThreadParam;
	param->itemDb = tsItemDb;

	param->thread = new std::thread(threadTsDuration, param);
	if (param->thread == NULL)
	{
		return -1;
	}

	threadParam = param;
	return 0;
}

TsItemDb* TsItemInfo::getTsItemDb()
{
	if (threadParam == nullptr)
	{
		if (initStaticDbAndThread() != 0)
		{
			LOG(ERROR) << " initStaticDbAndThread() failed";
			return nullptr;
		}
	}

	return tsItemDb;
}

int TsItemInfo::init(HlsId hlsId, int videoEncode)
{
	this->hlsId = hlsId;
	this->videoEncode = videoEncode;

	return initStaticDbAndThread();
}

void TsItemInfo::setNewFilePath(const std::string& path)
{
	filePath = path;
}

void TsItemInfo::commitTs(long long startAppendOffset, long long endAppendOffset, long long startTimestamp, long long startDts, long long startPts, int duration)
{
	if (endAppendOffset <= startAppendOffset)
	{
		LOG(ERROR) << "endAppendOffset <= startAppendOffset " << endAppendOffset << " " << startAppendOffset;
		return;
	}
	if (threadParam == NULL)
	{
		LOG(ERROR) << "threadParam is null";
		return;
	}

	LOG(INFO) << "db " << hlsId  << " s=" << startAppendOffset << " e=" << endAppendOffset << " dur=" << duration << " " << filePath;
	// write ts item info into database

	TsDbItem item;
	item.duration = duration;
	item.endAppendOffset = endAppendOffset;
	item.filePath = filePath; 
	item.startAppendDts = startDts;
	item.startAppendPts = startPts;
	item.startAppendOffset = startAppendOffset;
	item.startTimestamp = startTimestamp;
	item.hlsId = hlsId;
	item.encode = videoEncode;

	lockThreadParam.lock();

	if (threadParam->lsItems.size() < 1000 * 60)
	{
		threadParam->lsItems.push_back(item);
	}
	else
	{
		LOG(WARNING) << " database insert too many items . drop " << threadParam->lsItems.size() << " "
					 << hlsId << " " << startTimestamp
					 << " " << startDts << " " << startAppendOffset << " " << endAppendOffset << " " << filePath << " " << duration;
	}
	
	lockThreadParam.unlock();
}

void TsItemInfo::threadTsDuration(OneTsThreadParam* threadParam)
{
	int drop = 0;

	for (;;)
	{
		std::list<TsDbItem> items;

		lockThreadParam.lock();
		threadParam->lsItems.swap(items);
		lockThreadParam.unlock();

		if (items.size() > 9000)
		{
			++drop;
			LOG(WARNING) << "threadTsDuration packets deposited " << int(items.size()) << " drop " << drop;
			continue;
		}		

		if (items.size() > 0)
		{
			long long start = gettimeofday();
			threadParam->itemDb->insertItems(items);
			long long end = gettimeofday();
			if (end - start >= 1000)
			{
				LOG(WARNING) << "insertItems consume " << end - start << " " << items.size();
			}
			if (items.size() > 1000)
				LOG(WARNING) << "insertItems over one item " << items.size();
		}

		int sleep = 60000;  // for batch inserting into database.    
        std::this_thread::sleep_for(std::chrono::milliseconds(sleep));   
	}
}
