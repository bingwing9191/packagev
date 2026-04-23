#include "glog/logging.h"
#include "./json/json.h"
#include "../Common/Utility.h"
#include <fstream>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <set>
#include "./AwsNodeMan.h"
#include "../Common/Utility.h"

void releaseAwsClientCfg(std::vector<Aws::Client::ClientConfiguration *> *shareConfig);

#define MIN_NODE_QUALITY 0
#define MAX_NODE_QUALITY 10

#define AWS_NODE_QUALITY_GOOD_INCREASE 2
#define AWS_NODE_QUALITY_BAD_DECREASE -5

AwsNodeMan::AwsNodeMan()
{
	Aws::SDKOptions options;
	Aws::InitAPI(options);
	_nextTerribleNode = 0;

	_nodeId = -1;
}

AwsNodeMan::~AwsNodeMan()
{
	if (_listUploadThread)
	{
		_listUploadActive = false;
		_listUploadThread->join();
		delete _listUploadThread;
		_listUploadThread = nullptr;
	}

	releaseAwsClientCfg(&_shareAwsClientCfg);
	Aws::SDKOptions options;
	Aws::ShutdownAPI(options);
}

int AwsNodeMan::init()
{
	AwsNodeManCfg cfg;
	if (loadConfig(cfg) != 0)
		return -1;

	if (cfg.nodes.empty())
	{
		LOG(ERROR) << "AwsNodeMan . empty nodes in config";
		return -1;
	}
	if (cfg.bucket.empty())
	{
		LOG(ERROR) << "AwsNodeMan . empty bucket in config";
		return -1;
	}

	std::vector<Aws::Client::ClientConfiguration *> shareConfig;
	if (initAwsClientCfg(&cfg, &shareConfig) != 0)
	{
		LOG(ERROR) << "initAwsClientCfg failed";
		return -1;
	}

	_config = cfg;
	_shareAwsClientCfg = shareConfig;
	for (auto v : _config.nodes)
	{
		LOG(INFO) << "config . aws node " << v.url;
	}
	LOG(INFO) << "config . aws bucket " << _config.bucket << " tsSegmentMaxSize " << _config.tsSegmentMaxSize;

	_listUploadActive = true;
	auto listUploadParam = new ListUploadParam;
	listUploadParam->awsNodeMan = this;
	listUploadParam->active = &_listUploadActive;

	auto thread = new std::thread(threadListUpload, listUploadParam);
	if (thread == nullptr)
	{
		delete listUploadParam;
		listUploadParam = nullptr;
		return -1;
	}
	_listUploadThread = thread;

	return 0;
}

int AwsNodeMan::loadConfig(AwsNodeManCfg &config)
{
	config.nodes.clear();

	std::string path = getWorkPath();
	path += OsLayer::getPathSlash();
	path += "awsSdkCfg.json";

	Json::Reader reader;
	Json::Value root;

	std::ifstream is;
	is.open(path.c_str(), std::ios::binary);
	if (reader.parse(is, root, false))
	{
		auto nodes = root["nodes"];
		int sz = nodes.size();

		for (int i = 0; i < sz; ++i)
		{
			auto &one = nodes[i];
			auto url = one.get("url", "").asString();
			auto region = one.get("region", "").asString();
			auto accessKey = one.get("accessKey", "").asString();
			auto secretKey = one.get("secretKey", "").asString();

			AwsNodeManCfgNode node;
			node.url = url;
			node.region = region;
			node.accessKey = accessKey;
			node.secretKey = secretKey;

			config.nodes.push_back(node);
		}

		std::string bucket = root.get("bucket", "").asString();
		int tsSegmentMaxSize = root.get("tsSegmentMaxSize", 1024 * 1024).asInt(); // the unit is Kb.

		config.bucket = bucket;
		config.tsSegmentMaxSize = tsSegmentMaxSize;

		is.close();
		return 0;
	}
	else
	{
		LOG(ERROR) << "json reader.parse " << path;
	}

	is.close();
	return -1;
}

void releaseAwsClientCfg(std::vector<Aws::Client::ClientConfiguration *> *shareConfig)
{
	for (auto i = shareConfig->begin(); i != shareConfig->end(); ++i)
	{
		if ((*i) != nullptr)
		{
			delete (*i);
			*i = nullptr;
		}
	}
}

int AwsNodeMan::initAwsClientCfg(AwsNodeManCfg *config, std::vector<Aws::Client::ClientConfiguration *> *shareConfig)
{
	for (auto i = config->nodes.begin(); i != config->nodes.end(); ++i)
	{
		auto clientCfg = new Aws::Client::ClientConfiguration; // the damn new Aws::Client::ClientConfiguration consume lots of time.
		if (clientCfg == nullptr)
		{
			releaseAwsClientCfg(shareConfig);
			return -1;
		}

		clientCfg->region = i->region;
		clientCfg->verifySSL = false;
		clientCfg->scheme = Aws::Http::Scheme::HTTP;
		clientCfg->endpointOverride = i->url;

		shareConfig->push_back(clientCfg);

		i->awsClientCfg = clientCfg;
	}

	return 0;
}

std::string AwsNodeMan::getBucket()
{
	return _config.bucket;
}

int AwsNodeMan::getTsSegmentMaxSize()
{
	return _config.tsSegmentMaxSize;
}

int AwsNodeMan::getBestNode(AwsNodeManCfgNode *node)
{
	std::lock_guard<std::mutex> lck(_lockCommon);

	node->clear();

	if (_config.nodes.empty())
		return -1;

	int id = -1;
	int bestQuality = 0;
	for (int i = 0; i < _config.nodes.size(); ++i)
	{
		AwsNodeManCfgNode n = _config.nodes[i]; // no node balance.
		if (n.quality > bestQuality)
		{
			id = i;
			bestQuality = n.quality;
		}
	}

	if (id >= 0)
	{
		*node = _config.nodes[id];
	}
	else
	{
		id = _nextTerribleNode % _config.nodes.size();
		_nextTerribleNode++;
		*node = _config.nodes[id];
		LOG(WARNING) << "all nodes are not available, pick up one in round robin " << node->url;
	}

	return id;
}

void AwsNodeMan::updateNodeQuality(int nodeId, int quality)
{
	std::lock_guard<std::mutex> lck(_lockCommon);

	if (nodeId < 0 || nodeId >= _config.nodes.size())
	{
		LOG(ERROR) << "wrong param " << nodeId << " " << quality;
		return;
	}

	_config.nodes[nodeId].quality += quality;
	if (_config.nodes[nodeId].quality < MIN_NODE_QUALITY)
		_config.nodes[nodeId].quality = MIN_NODE_QUALITY;
	if (_config.nodes[nodeId].quality > MAX_NODE_QUALITY)
		_config.nodes[nodeId].quality = MAX_NODE_QUALITY;
}

void AwsNodeMan::threadListUpload(ListUploadParam *threadParam)
{
	if (threadParam)
	{
		long long lastRepareTime = 0;
		long long lastDetectNodeQuality = 0;
		for (; *threadParam->active;)
		{
			auto now = gettimeofday();
			if (now - lastDetectNodeQuality > 1000 * 9) // 10 second, too frequently ?
			{
				// detect node quality.
				lastDetectNodeQuality = now;

				for (int i = 0; i < threadParam->awsNodeMan->_config.nodes.size(); ++i)
				{
					AwsNodeManCfgNode node = threadParam->awsNodeMan->_config.nodes[i]; // no node balance.
					Aws::Auth::AWSCredentials cred(node.accessKey, node.secretKey);
					Aws::S3::S3Client client(cred, *node.awsClientCfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Always, false);

					threadParam->awsNodeMan->probeAwsNodeQuality(i, &client);
				}

				for (int i = 0; i < threadParam->awsNodeMan->_config.nodes.size(); ++i)
				{
					AwsNodeManCfgNode node = threadParam->awsNodeMan->_config.nodes[i];
					LOG(INFO) << " node " << node.url << " quality " << node.quality;
				}
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1000 * 2));
		}

		delete threadParam;
	}

	LOG(INFO) << "exit threadListUpload";
}

void AwsNodeMan::probeAwsNodeQuality(int nodeId, Aws::S3::S3Client *client)
{
	std::vector<ListUploadItem> listResult;
	int resListUpload = listUpload(client, getBucket(), 1, &listResult);
	if (resListUpload != -2)
	{
		if (resListUpload == 0)
		{
			updateNodeQuality(nodeId, AWS_NODE_QUALITY_GOOD_INCREASE);
		}
	}
	else
	{
		updateNodeQuality(nodeId, AWS_NODE_QUALITY_BAD_DECREASE);
	}
}

int AwsNodeMan::listUpload(Aws::S3::S3Client *client, const std::string &bucket, int maxUpload, std::vector<ListUploadItem> *listResult)
{
	listResult->clear();

	Aws::S3::Model::ListMultipartUploadsRequest request;
	request.SetBucket(bucket.c_str());
	request.SetMaxUploads(maxUpload);

	auto response = client->ListMultipartUploads(request);
	if (response.IsSuccess())
	{
		for (auto v : response.GetResult().GetUploads())
		{
			ListUploadItem item;
			item.key = v.GetKey();
			item.uploadId = v.GetUploadId();
			auto initiated = v.GetInitiated();
			item.initTime = (initiated.Millis()) / 1000;

			listResult->push_back(item);
		}

		return 0;
	}
	else
	{
		auto error = response.GetError();
		auto responseCode = (int)error.GetResponseCode(); // (int)error.GetResponseCode() return -1 if the server can't be connected, but -1 means 'REQUEST_NOT_MADE = -1,', so we judge error.GetMessage() instead.
		std::string errStr = error.GetMessage();		  // curlCode: 7, Couldn't connect to server
		LOG(ERROR) << "ListMultipartUploads fail " << bucket << " " << maxUpload << " " << responseCode << "." << errStr;

		if (errStr.find("connect") != std::string::npos)
		{
			return -2; // -2 mean the server can't connect .
		}
	}

	return -1;
}

