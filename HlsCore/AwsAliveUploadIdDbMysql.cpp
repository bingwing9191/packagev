#include "glog/logging.h"
#include "./AwsAliveUploadIdDbMysql.h"
#include <string>

AwsAliveUploadIdDbMysql::AwsAliveUploadIdDbMysql()
{
}

AwsAliveUploadIdDbMysql::~AwsAliveUploadIdDbMysql()
{
}

int AwsAliveUploadIdDbMysql::insertUploadId(const std::string &key, const std::string &uploadId, const std::string &videoProcessId)
{
    DbMysqlConnection db(this);
    auto connection = db.getConnection();

    std::string whole;
    char sql[512];

    whole = "INSERT INTO aws_alive_upload(`key`, `upload_id`, `update`,"
            "`video_process_id`)"
            "VALUES ";
    sprintf(sql, "('%s', '%s', UNIX_TIMESTAMP(),'%s')",
            key.c_str(), uploadId.c_str(), videoProcessId.c_str());
    whole += sql;

    try
    {
        mysqlpp::Query query = connection->query();
        query << whole << std::endl;
        query.execute(); // suchuhui note : cause exception without the first connction of this->connection ? verify it .
        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "insert failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "insert failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "insert failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "insert error , unknown exception" << whole;
    }

    return -1;
}

int AwsAliveUploadIdDbMysql::delUploadId(const std::string &uploadId)
{
    DbMysqlConnection db(this);
    auto connection = db.getConnection();

    std::string whole;
    whole = "delete from aws_alive_upload where `upload_id`=";
    whole += "'";
    whole += uploadId;
    whole += "'";

    try
    {
        mysqlpp::Query query = connection->query();
        query << whole << std::endl;
        query.execute(); // suchuhui note : cause exception without the first connction of this->connection ? verify it .
        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "delete failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "delete failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "delete failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "delete error , unknown exception" << whole;
    }

    return -1;
}

int AwsAliveUploadIdDbMysql::updateAliveBatchUploadId(const std::string &videoProcessId)
{
    DbMysqlConnection db(this);
    auto connection = db.getConnection();

    std::string whole;
    whole = "update aws_alive_upload set `update` = UNIX_TIMESTAMP() where `videoProcessId`=";
    whole += "'";
    whole += videoProcessId;
    whole += "'";

    try
    {
        mysqlpp::Query query = connection->query();
        query << whole << std::endl;
        query.execute(); // suchuhui note : cause exception without the first connction of this->connection ? verify it .
        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "update error , unknown exception" << whole;
    }

    return -1;
}

int AwsAliveUploadIdDbMysql::updateAliveBatchUploadId(const std::vector<std::string>& uploadIds)
{
    if (uploadIds.empty())
        return 0;

    DbMysqlConnection db(this);
    auto connection = db.getConnection();

    std::string whole;
    whole = "update aws_alive_upload set `update`=UNIX_TIMESTAMP() where `upload_id` in ";
    whole += "(";

    int count = 0;
    for(auto id : uploadIds)
    {
        if (count++ > 0)
            whole += ",";
        whole += "'";
        whole += id;
        whole += "'";
    }
    whole += ")";

    try
    {
        mysqlpp::Query query = connection->query();
        query << whole << std::endl;
        query.execute(); // suchuhui note : cause exception without the first connction of this->connection ? verify it .
        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "update failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "update error , unknown exception" << whole;
    }

    return -1;    
}

int AwsAliveUploadIdDbMysql::getOneExpireUploadId(std::string *key, std::string *uploadId, std::string *videoProcessId)
{
    DbMysqlConnection db(this);
    auto connection = db.getConnection();

    key->clear();
    uploadId->clear();
    videoProcessId->clear();

    std::string whole;
    whole = "select `key`, `upload_id`, `video_process_id` from aws_alive_upload where `update` < UNIX_TIMESTAMP() - 600 limit 1";

    try
    {
        mysqlpp::Query query = connection->query(whole);
        mysqlpp::StoreQueryResult result = query.store();

        for (auto it = result.begin(); it != result.end(); ++it)
        {
            mysqlpp::Row row = *it;

            if (row[0].is_null() == false)
            {
                *key = (const char *)row[0];
            }
            if (row[1].is_null() == false)
            {
                *uploadId = (const char *)row[1];
            }
            if (row[2].is_null() == false)
            {
                *videoProcessId = (const char *)row[2];
            }

            return 1;
        }

        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "select failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "select failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "select failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "select error , unknown exception" << whole;
    }

    return -1;
}