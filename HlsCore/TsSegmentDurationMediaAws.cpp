#include "glog/logging.h"
#include "./TsSegmentDurationMediaAws.h"
#include "../Common/Utility.h"
#include <assert.h>
#include <limits.h>
#include <map>
#include <list>
#include <set>
#include <time.h>

#define AWS_NODE_QUALITY_GOOD_INCREASE 2
#define AWS_NODE_QUALITY_BAD_DECREASE -5

AwsNodeMan *TsSegmentDurationMediaAws::_awsNodeMan = nullptr;
AwsRebootCompleteGurantee *TsSegmentDurationMediaAws::_awsRebootCompleteGurantee = nullptr;
std::mutex TsSegmentDurationMediaAws::_lockUploadId;

TsSegmentDurationMediaAws::TsSegmentDurationMediaAws()
{
	_fileAppendFileSize = 0;

	_nodeId = -1;
	_awsClient = nullptr;
	_partId = 1; // start from 1, not 0
}

TsSegmentDurationMediaAws::~TsSegmentDurationMediaAws()
{
	auto start = gettimeofday();
	std::string awsCompleteUploadId;
	handleRemainingData(nullptr, &awsCompleteUploadId);
	relaseAwsClient();
	auto end = gettimeofday();
	if (end - start > 1000)
	{
		LOG(WARNING) << "~TsSegmentDurationMediaAws takes too long " << _hlsId << " milli-second " << end - start;
	}

	if (awsCompleteUploadId.size() > 0)
	{
		_awsRebootCompleteGurantee->reportCompleteUploadId(awsCompleteUploadId);
	}
}

void TsSegmentDurationMediaAws::relaseAwsClient()
{
	_nodeId = -1;
	if (_awsClient)
	{
		delete _awsClient;
		_awsClient = nullptr;
	}
}

int TsSegmentDurationMediaAws::initOnce(const std::string &videoProcessId)
{
	_awsNodeMan = new AwsNodeMan;
	if (_awsNodeMan == nullptr)
	{
		return -1;
	}
	if (_awsNodeMan->init() != 0)
	{
		return -1;
	}

	_awsRebootCompleteGurantee = new AwsRebootCompleteGurantee;
	if (_awsRebootCompleteGurantee == nullptr)
	{
		return -1;
	}
	if (_awsRebootCompleteGurantee->init(_awsNodeMan->getBucket(), videoProcessId, _awsNodeMan) != 0)
	{
		return -1;
	}

	return 0;
}

void TsSegmentDurationMediaAws::closeOne()
{
	if (_awsNodeMan)
	{
		delete _awsNodeMan;
		_awsNodeMan = nullptr;
	}
	if (_awsRebootCompleteGurantee)
	{
		delete _awsRebootCompleteGurantee;
		_awsRebootCompleteGurantee = nullptr;
	}
}

int TsSegmentDurationMediaAws::init(HlsId id, const std::string &base)
{
	_hlsId = id;
	return 0;
}

int TsSegmentDurationMediaAws::uploadPartListAndComplete(Aws::S3::S3Client *client, const std::string &bucket, const std::string &key, const std::string &uploadId)
{
	Aws::S3::Model::CompletedMultipartUpload completeUpload;
	int resComplete = -1;
	int resList = -1;
	resList = listUploadPart(client, bucket, key, uploadId, &completeUpload);
	if (resList == 0)
	{
		resComplete = completePart(client, &completeUpload, bucket, key, uploadId);
		if (resComplete == 0)
		{
			LOG(INFO) << "completePart success " << key << " " << uploadId;
		}
	}

	if (resList == 0 && resComplete == 0)
		return 0;
	if (resList == -2 || resComplete == -2)
		return -2;
	return -1;
}

int TsSegmentDurationMediaAws::makeAwsClient()
{
	if (_awsClient) // it's better to use the client formerly created, to guarantee it always uses the same aws node.
	{
		return 0;
	}

	int nodeId = -1;
	AwsNodeManCfgNode node;
	nodeId = _awsNodeMan->getBestNode(&node);
	if (nodeId >= 0)
	{
		Aws::Auth::AWSCredentials cred(node.accessKey, node.secretKey);
		Aws::S3::S3Client *client = new Aws::S3::S3Client(cred, *node.awsClientCfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Always, false);

		if (client)
		{
			LOG(INFO) << "makeAwsClient . new node " << node.url << " quality " << node.quality;
			_awsClient = client;
			_nodeId = nodeId;
			return 0;
		}
	}

	return -1;
}

void TsSegmentDurationMediaAws::handleRemainingData(std::string *resAwsCompleteKey, std::string *resAwsCompleteUploadId)
{
	if (resAwsCompleteKey)
		resAwsCompleteKey->clear();
	if (resAwsCompleteUploadId)
		resAwsCompleteUploadId->clear();

	std::string uploadId;
	{
		std::lock_guard<std::mutex> lck(_lockUploadId);
		uploadId = _uploadId;
	}

	LOG(INFO) << " TsSegmentDurationMediaAws::handleRemainingData " << _key << " " << uploadId;
	if (_key.size() > 0 && uploadId.size() > 0)
	{
		auto bucket = _awsNodeMan->getBucket();

		// 'upload part' the remaining data.
		if (_tsSegmentCache.size() > 0)
		{
			if (makeAwsClient() == 0)
			{
				int resUploadPart = uploadPart(_awsClient, bucket, _key, uploadId, _partId, _tsSegmentCache);
				if (resUploadPart == 0) // in fact, -1 can update the quality with AWS_NODE_QUALITY_GOOD_INCREASE too
				{
					_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);
				}
				else if (resUploadPart == -2)
				{
					_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
					relaseAwsClient();
				}
			}
			_tsSegmentCache.clear(); // make it simple, just clear it.
		}

		// list and complete.
		for (int i = 0; i < 5; ++i) // try 5 times and different nodes.
		{
			if (makeAwsClient() == 0)
			{
				int uploadCompleteRes = uploadPartListAndComplete(_awsClient, bucket, _key, uploadId);
				if (uploadCompleteRes != -2)
				{
					if (uploadCompleteRes == 0) // in fact, -1 can update the quality with AWS_NODE_QUALITY_GOOD_INCREASE too
						_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);
					break;
				}
				else
				{
					LOG(WARNING) << "the aws node is probably down " << _nodeId << " try another one ";
					_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
					relaseAwsClient();
				}
			}
			else
			{
				LOG(WARNING) << "no available node found " << _key << " " << uploadId;
				break;
			}
		}

		// always set the *resAwsCompleteUploadId, ignore whether it's succeed or not eventually because we have try our best effort to uploadPartListAndComplete
		if (resAwsCompleteKey)
			*resAwsCompleteKey = _key;
		if (resAwsCompleteUploadId)
			*resAwsCompleteUploadId = uploadId;
	}
}

int TsSegmentDurationMediaAws::recreateRecordFile(bool handleTheRemaining, std::string *resKey, std::string *resUploadId)
{
	if (resKey)
		resKey->clear();
	if (resUploadId)
		resUploadId->clear();

	if (_hlsId.empty())
	{
		LOG(ERROR) << "zero _hlsId ";
		return -1;
	}

	// relaseAwsClient(handleTheRemaining);
	if (handleTheRemaining)
	{
		std::string awsCompleteUploadId;
		handleRemainingData(nullptr, &awsCompleteUploadId);
		if (awsCompleteUploadId.size() > 0)
		{
			_awsRebootCompleteGurantee->reportCompleteUploadId(awsCompleteUploadId);
		}
	}

	_key.clear();
	{
		std::lock_guard<std::mutex> lck(_lockUploadId);
		_uploadId.clear();
	}
	_partId = 1; // part id starts from 1 in the next round
	_fileAppendFileSize = 0;
	_tsSegmentCache.clear();

	if (makeAwsClient() == 0)
	{
		char num[64];
		auto now = gettimeofday();
		sprintf(num, "%lld", now); // ignore there are two process creates the same key at the same time.

		std::string key = _hlsId;
		key += "_";
		key += num;

		std::string bucket = _awsNodeMan->getBucket();

		std::string uploadId;
		int resCreateUploadId = createMultiPartUpload(_awsClient, bucket, key, &uploadId);
		if (resCreateUploadId == 0) // in fact, -1 can update the quality with AWS_NODE_QUALITY_GOOD_INCREASE too
		{
			if (resKey)
				*resKey = key;
			if (resUploadId)
				*resUploadId = uploadId;
			_key = key;
			{
				std::lock_guard<std::mutex> lck(_lockUploadId);
				_uploadId = uploadId;
			}
			_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);

			return 0;
		}
		else if (resCreateUploadId == -2)
		{
			_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
			relaseAwsClient();
		}
	}

	return -1;
}

int TsSegmentDurationMediaAws::createMultiPartUpload(Aws::S3::S3Client *client,
													 const std::string &bucket, const std::string &key, std::string *uploadId)
{
	uploadId->clear();

	Aws::S3::Model::CreateMultipartUploadRequest request;
	request.SetBucket(bucket.c_str());
	request.SetKey(key.c_str());
	request.SetContentType("video/mp2t ts");

	auto response = client->CreateMultipartUpload(request);
	if (response.IsSuccess())
	{
		*uploadId = response.GetResult().GetUploadId();
		LOG(INFO) << "CreateMultipartUpload success " << key << " " << *uploadId;
		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "CreateMultipartUpload fail " << bucket << " " << key << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

// -2 mean the server can't connect .
int TsSegmentDurationMediaAws::listUploadPart(Aws::S3::S3Client *client,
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

		LOG(INFO) << "ListParts success " << key << " " << uploadId;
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

int TsSegmentDurationMediaAws::completePart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload,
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
		LOG(INFO) << "CompleteMultipartUpload success " << key << " " << uploadId;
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

//	return	:	0		-	success
//				-1		-	system error .
int TsSegmentDurationMediaAws::appendTsSegment(long long timestamp, int duration, const char *data, int len, std::string &newFilePath, long long &fileStartOffset, long long &fileEndOffset)
{
	newFilePath.clear();
	fileStartOffset = 0;
	fileEndOffset = 0;

	bool recreateFile = false;
	long long tsSegmentMaxSize = _awsNodeMan->getTsSegmentMaxSize();
	tsSegmentMaxSize *= 1024;					 // the unix is Kb.
	if (_fileAppendFileSize >= tsSegmentMaxSize) // the unix is Kb.
	{
		LOG(INFO) << "file too large , split it " << _hlsId << " " << _fileAppendFileSize;
		recreateFile = true;
	}

	{
		std::lock_guard<std::mutex> lck(_lockUploadId);
		if (_uploadId.empty() || _awsClient == nullptr) // the former recreateRecordFile failed, so we need to recreateRecordFile again
			recreateFile = true;
	}

	if (recreateFile)
	{
		std::string key, uploadId;
		if (recreateRecordFile(true, &key, &uploadId) != 0)
		{
			LOG(ERROR) << "recreateRecordFile failed " << _hlsId;
			return -1;
		}
		newFilePath = key;

		if (_awsRebootCompleteGurantee)
		{
			_awsRebootCompleteGurantee->reportNewUploadId(key, uploadId);
		}
	}

	fileStartOffset = _fileAppendFileSize;
	int appendRes = appendToFile(data, len); // the first frame of the file (when the file offset is zero) must be i-frame, which includes the sps-pps .
											 // the outside caller guarantee that the first frame of the ts segment refered by data and len is i-frame .

	if (appendRes != 0)
	{
		// to do . it's better to consult the aws node to get the upload state and check out if the upload operation is succeed or not.
		// it's better to cache the data and appendToFile next time or else the data with large ts segment will lose.
		std::string key, uploadId;
		if (recreateRecordFile(true, &key, &uploadId) != 0)
		{
			LOG(ERROR) << "recreateRecordFile failed " << _hlsId;
		}
		newFilePath = key;

		if (_awsRebootCompleteGurantee)
		{
			_awsRebootCompleteGurantee->reportNewUploadId(key, uploadId);
		}

		return -1;
	}
	fileEndOffset = _fileAppendFileSize;

	return 0;
}

int TsSegmentDurationMediaAws::uploadPart(Aws::S3::S3Client *client,
										  const std::string &bucket, const std::string &key, const std::string &uploadId, int partId,
										  const std::string &data)
{
	if (client == nullptr)
	{
		LOG(ERROR) << "client is nullptr" << key << " " << uploadId;
		return -1;
	}
	Aws::S3::Model::UploadPartRequest request;
	request.SetBucket(bucket.c_str());
	request.SetKey(key.c_str());
	request.SetPartNumber(partId);
	request.SetUploadId(uploadId.c_str());

	Aws::StringStream ss;
	ss << data;

	std::shared_ptr<Aws::StringStream> streamPtr = Aws::MakeShared<Aws::StringStream>("WriteStream::Upload" /* log id */, ss.str());
	request.SetBody(streamPtr);
	Aws::Utils::ByteBuffer md5(Aws::Utils::HashingUtils::CalculateMD5(*streamPtr));
	request.SetContentMD5(Aws::Utils::HashingUtils::Base64Encode(md5));

	auto startPos = streamPtr->tellg();
	streamPtr->seekg(0LL, streamPtr->end);
	request.SetContentLength(static_cast<long>(streamPtr->tellg()));
	streamPtr->seekg(startPos);

	auto response = client->UploadPart(request);
	if (response.IsSuccess())
	{
		LOG(INFO) << "UploadPart success " << key << " uploadId " << uploadId << " pardId " << partId << " size " << data.size();
		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "UploadPart fail " << key << " " << uploadId << " " << partId << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

#define AWS_PART_UPLOAD_MIN 1024 * 1024 * 5

int TsSegmentDurationMediaAws::appendToFile(const char *data, int len)
{
	LOG(INFO) << " prepare to write TS, _hlsId" << _hlsId;

	_tsSegmentCache.append(data, len);
	_fileAppendFileSize += len;
	if (_tsSegmentCache.size() < AWS_PART_UPLOAD_MIN)
		return 0;

	std::string uploadId;
	{
		std::lock_guard<std::mutex> lck(_lockUploadId);
		uploadId = _uploadId;
	}

	auto bucket = _awsNodeMan->getBucket();
	long long startTime = gettimeofday();
	int resUploadPart = uploadPart(_awsClient, bucket, _key, uploadId, _partId, _tsSegmentCache);
	long long endTime = gettimeofday();

	if (endTime - startTime >= 2000)
	{
		LOG(WARNING) << " write file consume " << endTime - startTime << " " << _tsSegmentCache.size() << " " << _key << " " << uploadId << " " << _partId;
	}
	else
		LOG(INFO) << " write file consume " << endTime - startTime << " " << _tsSegmentCache.size() << " " << _key << " " << uploadId << " " << _partId;

	if (resUploadPart == 0)
	{
		_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);
		_partId++;
		_tsSegmentCache.clear();
	}
	else if (resUploadPart == -2)
	{
		_awsNodeMan->updateNodeQuality(_nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
		relaseAwsClient(); // relase the client in order to let the recreateRecordFile use another aws node. _tsSegmentCache.clear() dont clear.
		return -1;
	}

	if (_tsSegmentCache.size() > AWS_PART_UPLOAD_MIN + 1024 * 1024 * 2)
	{
		LOG(ERROR) << "give up uploading this part after trying several times " << _key << " " << uploadId << " " << _partId << " " << _tsSegmentCache.size();
		return -1;
	}

	return 0;
}

int TsSegmentDurationMediaAws::readFile(const std::string &path, unsigned long long offset, unsigned long long size, std::string &data)
{
	data.clear();

	int nodeId = -1;
	AwsNodeManCfgNode node;
	nodeId = _awsNodeMan->getBestNode(&node);
	if (nodeId >= 0)
	{
		Aws::Auth::AWSCredentials cred(node.accessKey, node.secretKey);
		Aws::S3::S3Client client(cred, *node.awsClientCfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Always, false);

		std::string bucket = _awsNodeMan->getBucket();
		std::string key = path;
		int resDownload = downloadPart(&client, bucket, key, offset, size, &data);
		if (resDownload == 0)
		{
			_awsNodeMan->updateNodeQuality(nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);
			return 0;
		}
		if (resDownload == -2)
		{
			_awsNodeMan->updateNodeQuality(nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
		}
	}

	return -1;
}

int TsSegmentDurationMediaAws::downloadPart(Aws::S3::S3Client *client,
											const std::string &bucket, const std::string &key, unsigned long long offset, unsigned long long size,
											std::string *data)
{
	if (key.size() == 0 || size == 0)
	{
		LOG(ERROR) << "downloadPart fail, wrong param " << key << " " << offset << " " << size;
		return -1;
	}
	data->clear();

	char range[64];
	sprintf(range, "bytes=%llu-%llu", offset, offset + size - 1);

	Aws::S3::Model::GetObjectRequest request;
	request.WithBucket(bucket.c_str()).WithKey(key.c_str()).WithRange(range);
	auto response = client->GetObject(request);
	if (response.IsSuccess())
	{
		Aws::StringStream ss;
		ss << response.GetResult().GetBody().rdbuf();
		*data = ss.str();

		LOG(INFO) << "download GetObject success " << key << " " << range << " exact size " << data->size();
		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "GetObject fail " << key << " " << range << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

// keep alive the task, when the current process is cored, other process will hand over the task and complete it. only for aws store, file store has no need to implement this function.
void TsSegmentDurationMediaAws::keepAlivePreventProcessReboot()
{
	std::string uploadId;
	{
		std::lock_guard<std::mutex> lck(_lockUploadId);
		uploadId = _uploadId;
	}
	if (uploadId.size() > 0)
	{
		_awsRebootCompleteGurantee->reportAliveUploadId(uploadId);
	}
}