#pragma once

#include <string>
#include <vector>
#include <thread>
#include <set>
#include "./AwsAliveUploadIdDbMysql.h"
#include "./AwsNodeMan.h"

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

// to guarantee the completion of each file from aws when the videoHttpHls is rebooted.
class AwsRebootCompleteGurantee
{
public:
	AwsRebootCompleteGurantee();

	~AwsRebootCompleteGurantee();

	int init(const std::string awsBucket, const std::string &videoProcessId, AwsNodeMan* awsNodeMan);

	void reportNewUploadId(const std::string &key, const std::string &uploadId);

	void reportAliveUploadId(const std::string &uploadId);

	void reportCompleteUploadId(const std::string &uploadId);

private:
	static void funcThreadAliveUploadId(AwsRebootCompleteGurantee *me);

	static void funcThreadTimeoutUploadId(AwsRebootCompleteGurantee *me);

	// -2 mean the server can't connect .
	int listUploadPart(Aws::S3::S3Client *client,
					   const std::string &bucket, const std::string &key, const std::string &uploadId,
					   Aws::S3::Model::CompletedMultipartUpload *completeUpload);

	int listUploadPartAndComplete(Aws::S3::S3Client *client, const std::string &key, const std::string &uploadId);

	int completePart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload,
							 const std::string &bucket, const std::string &key, const std::string &uploadId);

	int abortPart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload,
						  				const std::string &bucket, const std::string &key, const std::string &uploadId);

private:
	std::string _awsBucket;
	std::string _videoProcessId;

	std::mutex _lockCommon;
	std::thread *_threadAliveUploadId;
	std::thread *_threadTimeoutUploadId;
	std::set<std::string> _reportAliveUploadId;
	bool _threadCommonActive;
	AwsAliveUploadIdDbMysql _awsAliveUploadIdMysql;
	AwsAliveUploadIdDbMysql _awsTimeoutUploadIdMysql;

	AwsNodeMan* _awsNodeMan;
};
