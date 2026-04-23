#include "glog/logging.h"
#include "./AwsRebootCompleteGurantee.h"
#include "../Common/Config.h"
#include "./Common/Utility.h"
#include <set>
#include <vector>
#include <unistd.h>

AwsRebootCompleteGurantee::AwsRebootCompleteGurantee()
{
	_threadAliveUploadId = nullptr;
	_threadTimeoutUploadId = nullptr;
	_threadCommonActive = true;
	_awsNodeMan = nullptr;
}

AwsRebootCompleteGurantee::~AwsRebootCompleteGurantee()
{
	_threadCommonActive = false;
	if (_threadAliveUploadId)
	{
		_threadAliveUploadId->join();
		delete _threadAliveUploadId;
		_threadAliveUploadId = nullptr;
	}
	if (_threadTimeoutUploadId)
	{
		_threadTimeoutUploadId->join();
		delete _threadTimeoutUploadId;
		_threadTimeoutUploadId = nullptr;
	}
}

int AwsRebootCompleteGurantee::init(const std::string awsBucket, const std::string &videoProcessId, AwsNodeMan *awsNodeMan)
{
	_awsBucket = awsBucket;
	_videoProcessId = videoProcessId;
	_awsNodeMan = awsNodeMan;

	Config *config = makeConfigInstance();
	DbConfig dbConfig = config->getDbConifg();

	if (_awsAliveUploadIdMysql.init(dbConfig.ip.c_str(), dbConfig.port, dbConfig.account.c_str(), dbConfig.password.c_str(), dbConfig.database.c_str()) != 0)
	{
		LOG(WARNING) << "_awsAliveUploadIdMysql.init failed"; // it's not viewed as fetal failure because tsItemDb has retry mechanism .
															  // the logic in MediaRecorderMan::onMediaDescribe will lose a stream if the code in here returns -1, therefor let the db module retry
	}
	if (_awsTimeoutUploadIdMysql.init(dbConfig.ip.c_str(), dbConfig.port, dbConfig.account.c_str(), dbConfig.password.c_str(), dbConfig.database.c_str()) != 0)
	{
		LOG(WARNING) << "_awsTimeoutUploadIdMysql.init failed"; // it's not viewed as fetal failure because tsItemDb has retry mechanism .
																// the logic in MediaRecorderMan::onMediaDescribe will lose a stream if the code in here returns -1, therefor let the db module retry
	}

	auto thread = new std::thread(funcThreadAliveUploadId, this);
	if (thread == nullptr)
	{
		return -1;
	}
	_threadAliveUploadId = thread;

	thread = new std::thread(funcThreadTimeoutUploadId, this);
	if (thread == nullptr)
	{
		return -1;
	}
	_threadTimeoutUploadId = thread;

	return 0;
}

void AwsRebootCompleteGurantee::reportNewUploadId(const std::string &key, const std::string &uploadId)
{
	if (_awsAliveUploadIdMysql.insertUploadId(key, uploadId, _videoProcessId) != 0)
	{
		LOG(ERROR) << "insertUploadId failed " << key << " " << uploadId << " " << _videoProcessId;
	} // note : cache it and redo.
}

void AwsRebootCompleteGurantee::reportCompleteUploadId(const std::string &uploadId)
{
	if (_awsAliveUploadIdMysql.delUploadId(uploadId) != 0)
	{
		LOG(ERROR) << "delUploadId failed "
				   << " " << uploadId;
	} // note : cache it and redo.
}

void AwsRebootCompleteGurantee::reportAliveUploadId(const std::string &uploadId)
{
	std::lock_guard<std::mutex> lck(_lockCommon);

	_reportAliveUploadId.insert(uploadId);
}

void AwsRebootCompleteGurantee::funcThreadAliveUploadId(AwsRebootCompleteGurantee *me)
{
	for (; me->_threadCommonActive;)
	{
		std::vector<std::string> uploadIds;
		{
			std::lock_guard<std::mutex> lck(me->_lockCommon);
			for (auto id : me->_reportAliveUploadId)
			{
				uploadIds.push_back(id);
			}
			me->_reportAliveUploadId.clear();
		}

		if (uploadIds.size() > 0)
		{
			me->_awsAliveUploadIdMysql.updateAliveBatchUploadId(uploadIds);
		}

		long long sleep = 1000 * 60;
		std::this_thread::sleep_for(std::chrono::milliseconds(sleep));
	}

	LOG(INFO) << "exit thread AwsRebootCompleteGurantee::funcThreadCommon";
}

void AwsRebootCompleteGurantee::funcThreadTimeoutUploadId(AwsRebootCompleteGurantee *me)
{
	unsigned int pid = (unsigned int)getpid();
	pid = pid % 13;
	sleep(pid); // just to avoid all videoHttpHls process call _awsAliveUploadIdMysql.getOneExpireUploadId at the same time.

	for (; me->_threadCommonActive;)
	{
		Aws::S3::S3Client *client = nullptr;
		Aws::Auth::AWSCredentials *cred = nullptr;

		for (; me->_threadCommonActive;)
		{
			std::string expireKey, expireUploadId, expireVideoProcessId;
			if (me->_awsTimeoutUploadIdMysql.getOneExpireUploadId(&expireKey, &expireUploadId, &expireVideoProcessId) == 1)
			{
				LOG(INFO) << "get one expire aws upload id " << expireKey << " " << expireUploadId << " videoProcessId " << expireVideoProcessId;

				if (client == nullptr)
				{
					int nodeId = -1;
					AwsNodeManCfgNode node;
					nodeId = me->_awsNodeMan->getBestNode(&node);
					if (nodeId >= 0)
					{
						cred = new Aws::Auth::AWSCredentials(node.accessKey, node.secretKey);
						if (cred)
							client = new Aws::S3::S3Client(*cred, *node.awsClientCfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Always, false);
					}
				}

				if (client)
				{
					auto startList = gettimeofday();
					if (me->listUploadPartAndComplete(client, expireKey, expireUploadId) == 1)
					{
						LOG(INFO) << "completePart one expire aws upload id " << expireKey << " " << expireUploadId << " videoProcessId " << expireVideoProcessId;
					}
					auto endList = gettimeofday();
					if (endList - startList > 1000)
					{
						LOG(INFO) << "completePart one expire aws upload id, took too long " << expireKey << " " << expireUploadId << " videoProcessId " << expireVideoProcessId << " took " << endList - startList;
					}

					me->_awsTimeoutUploadIdMysql.delUploadId(expireUploadId); // delete the upload id from database, neglect the failure of completePart because we have try out best.
				}
				else
				{
					if (cred)
					{
						delete cred;
					}

					LOG(WARNING) << "empty client, should not happen " << expireKey << " " << expireUploadId << " videoProcessId " << expireVideoProcessId;
					std::this_thread::sleep_for(std::chrono::milliseconds(1000));
				}
			}
			else
			{
				break;
			}
		}

		if (client)
			delete client;
		if (cred)
			delete cred;

		long long sleep = 1000 * 60 * 2;
		std::this_thread::sleep_for(std::chrono::milliseconds(sleep));
	}

	LOG(INFO) << "exit thread AwsRebootCompleteGurantee::funcThreadTimeoutUploadId";
}

// -2 mean the server can't connect .
int AwsRebootCompleteGurantee::listUploadPart(Aws::S3::S3Client *client,
											  const std::string &bucket, const std::string &key, const std::string &uploadId,
											  Aws::S3::Model::CompletedMultipartUpload *completeUpload)
{
	Aws::S3::Model::ListPartsRequest request;
	request.SetBucket(bucket.c_str());
	request.SetKey(key.c_str());
	request.SetUploadId(uploadId.c_str());

	auto response = client->ListParts(request);
	if (response.IsSuccess())
	{
		auto result = response.GetResult();
		auto parts = result.GetParts();

		for (auto v : parts)
		{
			Aws::S3::Model::CompletedPart completedPart1;
			completedPart1.SetPartNumber(v.GetPartNumber());
			completedPart1.SetETag(v.GetETag());

			completeUpload->AddParts(completedPart1);
		}

		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "ListParts fail " << key << " " << uploadId << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

int AwsRebootCompleteGurantee::listUploadPartAndComplete(Aws::S3::S3Client *client, const std::string &key, const std::string &uploadId)
{
	Aws::S3::Model::CompletedMultipartUpload completeUpload;
	int resList = listUploadPart(client, _awsBucket, key, uploadId, &completeUpload);
	if (resList == 0)
	{
		int resComplete = completePart(client, &completeUpload, _awsBucket, key, uploadId);
		int resAbort = -1;
		if (resComplete == 0)
		{
			LOG(INFO) << "completePart success " << key << " " << uploadId;
		}
		else
		{
			if (resComplete != -2)
			{
				LOG(ERROR) << "completePart fail, ready to force abort" << key << " " << uploadId;

				resAbort = abortPart(client, &completeUpload, _awsBucket, key, uploadId);
				if (resAbort == 0)
				{
					LOG(INFO) << "abortPart success " << key << " " << uploadId;
				}
			}
			else
			{
				// network error, re-try in the next round.
			}
		}

		if (resComplete == 0 || resAbort == 0)
		{
			return 1;
		}
	}

	return -1;
}

int AwsRebootCompleteGurantee::completePart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload,
											const std::string &bucket, const std::string &key, const std::string &uploadId)
{
	Aws::S3::Model::CompleteMultipartUploadRequest request;
	request.SetBucket(bucket.c_str());
	request.SetKey(key.c_str());
	request.SetUploadId(uploadId.c_str());
	request.WithMultipartUpload(*partUpload);

	auto response = client->CompleteMultipartUpload(request);
	if (response.IsSuccess())
	{
		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "CompleteMultipartUpload fail " << key << " " << uploadId << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

int AwsRebootCompleteGurantee::abortPart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload,
										 const std::string &bucket, const std::string &key, const std::string &uploadId)
{
	Aws::S3::Model::AbortMultipartUploadRequest request;

	request.SetBucket(bucket.c_str());
	request.SetKey(key.c_str());
	request.SetUploadId(uploadId.c_str());
	// request.WithMultipartUpload(*partUpload); // no need ?

	auto response = client->AbortMultipartUpload(request);
	if (response.IsSuccess())
	{
		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "AbortMultipartUpload fail " << key << " " << uploadId << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}