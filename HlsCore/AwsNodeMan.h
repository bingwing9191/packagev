#pragma once

#include <vector>
#include <thread> 
#include <mutex>

#include <aws/core/Aws.h>
#include <aws/s3/S3Client.h>
#include <aws/sts/model/Credentials.h>
#include <aws/core/auth/AWSCredentialsProvider.h>
#include <aws/s3/model/CreateMultipartUploadRequest.h>
#include <aws/core/utils/HashingUtils.h>
#include <aws/s3/model/CompleteMultipartUploadRequest.h>
#include <aws/s3/model/AbortMultipartUploadRequest.h>
#include <aws/s3/model/GetObjectRequest.h>
#include <aws/s3/model/UploadPartRequest.h>
#include <aws/s3/model/ListMultipartUploadsRequest.h>
#include <aws/s3/model/ListPartsRequest.h>

class AwsNodeManCfgNode
{
public:
	AwsNodeManCfgNode()
	{
		clear();
		quality = 5;
	}

	void clear()
	{
		url.clear();
		region.clear();
		accessKey.clear();
		secretKey.clear();
		quality = 0;
		awsClientCfg = nullptr;
	}

	std::string url;
	std::string region;
	std::string accessKey;
	std::string secretKey;
	int quality;				// 10 : best, 0 : most terrible		
	Aws::Client::ClientConfiguration* awsClientCfg;
};

class AwsNodeManCfg
{
public:
	AwsNodeManCfg()
	{
		tsSegmentMaxSize = 1024 * 1024; // the unit is Kb, default 1G to complete to the aws store node.
	}

	std::string bucket;
	int tsSegmentMaxSize;
	std::vector<AwsNodeManCfgNode> nodes;
};

class AwsNodeMan;
class ListUploadParam
{
public:
	ListUploadParam()
	{
		awsNodeMan = nullptr;
		active = nullptr;
	}

	AwsNodeMan* awsNodeMan;
	bool* active;
};

class ListUploadItem
{
public:
	ListUploadItem()
	{
		initTime = 0;
	}

	std::string key;
	std::string uploadId;
	int initTime;
};

class RepareUploadListItem
{
public:
	std::string key; // no need to store the upload id.
	Aws::S3::Model::CompletedMultipartUpload completedMultipartUpload;
};

class AwsNodeMan
{
public:
	AwsNodeMan();
	
	~AwsNodeMan();

	int init();

	std::string getBucket();

	int getTsSegmentMaxSize();

	// return :	node id	,	>= 0	-	success
	//						-1		-	fail 
	int getBestNode(AwsNodeManCfgNode* node);

	void updateNodeQuality(int nodeId, int quality);

private:
	int loadConfig(AwsNodeManCfg& config);

	int initAwsClientCfg(AwsNodeManCfg* config, std::vector<Aws::Client::ClientConfiguration*>* shareConfig);

	void releaseAwsClient();

	void probeAwsNodeQuality(int nodeId, Aws::S3::S3Client *client);	

	static void threadListUpload(ListUploadParam *threadParam);

	static int listUpload(Aws::S3::S3Client *client, const std::string &bucket, int maxUpload, std::vector<ListUploadItem>* listResult);

private:
	AwsNodeManCfg _config;
	int _nextTerribleNode;  // all nodes are not available, so try to pick up the one not available in round robin.
	std::vector<Aws::Client::ClientConfiguration*> _shareAwsClientCfg;
	std::mutex _lockCommon;

	std::thread* _listUploadThread;
	bool _listUploadActive;

	int _nodeId;
};

