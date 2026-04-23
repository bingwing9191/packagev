#pragma once

#include <mutex>
#include <vector>
#include "./DbMysql.h"

class AwsAliveUploadIdDbMysql : public DbMysql
{
public:
	AwsAliveUploadIdDbMysql();

	~AwsAliveUploadIdDbMysql();

	int insertUploadId(const std::string& key, const std::string& uploadId, const std::string &videoProcessId);

    int delUploadId(const std::string& uploadId);

	int updateAliveBatchUploadId(const std::string& videoProcessId);

    int updateAliveBatchUploadId(const std::vector<std::string>& uploadIds);

    int getOneExpireUploadId(std::string* key, std::string* uploadId, std::string* expireVideoProcessId);

};

