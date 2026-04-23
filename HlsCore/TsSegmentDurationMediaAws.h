#pragma once

#include "./TsSegmentDurationMedia.h"
#include "./AwsNodeMan.h"
#include "./AwsRebootCompleteGurantee.h"

#include <aws/core/Aws.h>
#include <aws/s3/S3Client.h>
#include <aws/sts/model/Credentials.h>
#include <aws/core/auth/AWSCredentialsProvider.h>
#include <aws/s3/model/CreateMultipartUploadRequest.h>
#include <aws/core/utils/HashingUtils.h>
#include <aws/s3/model/CompleteMultipartUploadRequest.h>
#include <aws/s3/model/GetObjectRequest.h>
#include <aws/s3/model/UploadPartRequest.h>
#include <aws/s3/model/ListMultipartUploadsRequest.h>
#include <aws/s3/model/ListPartsRequest.h>

#include <vector>
#include <sstream>
#include <iostream>
#include <string>
#include <unistd.h>
#include <sys/time.h>
#include <sys/stat.h>

// TsSegmentDurationMediaAws
class TsSegmentDurationMediaAws : public TsSegmentDurationMedia
{
public:
	TsSegmentDurationMediaAws();

	~TsSegmentDurationMediaAws();

private: // all function reherited from TsSegmentDurationMedia
	int initOnce(const std::string& videoProcessId);

	void closeOne();

	int init(HlsId id, const std::string& base);

	// for writting :
	//	return	:	0		-	success
	//				-1		-	the file has recreated
	//				-2		-	the file has recreated, should handle the remaining data . 
	//				-10		-	system error .
	int appendTsSegment(long long timestamp, int duration, const char *data, int len, std::string &newFilePath, long long &fileStartOffset, long long &fileEndOffset);

	// for reading :
	int readFile(const std::string& path, unsigned long long offset, unsigned long long size, std::string& data);

	// keep alive the task, when the current process is cored, other process will hand over the task and complete it. only for aws store, file store has no need to implement this function.
	void keepAlivePreventProcessReboot();

private:
	int recreateRecordFile(bool handleTheRemaining, std::string* resKey, std::string* resUploadId);

	void relaseAwsClient();

	int appendToFile(const char* data, int len);

	int makeAwsClient();

	void handleRemainingData(std::string* resAwsCompleteKey, std::string* resAwsCompleteUploadId);

private:
	static int uploadPartListAndComplete(Aws::S3::S3Client *client, const std::string &bucket, const std::string &key, const std::string &uploadId);

	static int listUploadPart(Aws::S3::S3Client* client, const std::string& bucket, const std::string& key, const std::string& uploadId, Aws::S3::Model::CompletedMultipartUpload* completeUpload);
	
	static int completePart(Aws::S3::S3Client *client, Aws::S3::Model::CompletedMultipartUpload *partUpload, 
				const std::string &bucket, const std::string &key, const std::string &uploadId);

	static int createMultiPartUpload(Aws::S3::S3Client *client,
				const std::string &bucket, const std::string &key, std::string *uploadId);

	static int uploadPart(Aws::S3::S3Client *client, 
			const std::string &bucket, const std::string &key, const std::string &uploadId, int partId,
			const std::string& data);

	static int downloadPart(Aws::S3::S3Client *client,
											const std::string &bucket, const std::string &key, unsigned long long offset, unsigned long long size, 
											std::string* data);

private:
	HlsId _hlsId;

	long long _fileAppendFileSize;
	std::string _tsSegmentCache; 		// aws requests the caller to 'upload part' at least 5M data each time, so we cache the ts segment in memory.

	int _nodeId;
	Aws::S3::S3Client* _awsClient;

	std::string _key;
	std::string _uploadId;
	int _partId;
	static std::mutex _lockUploadId; // locking _uploadId is very lightweight, so we just use a common share lock, no need to create each lock of many TsSegmentDurationMediaAws objects.

	static AwsNodeMan* _awsNodeMan;
	static AwsRebootCompleteGurantee* _awsRebootCompleteGurantee;
};

