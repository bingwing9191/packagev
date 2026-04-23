#include "glog/logging.h"
#include "./TsItemDbMysql.h"
#include "mysql++.h"
#include <string>
#include <iostream>
#include <algorithm>

#include "../Common/Utility.h"
using namespace mysqlpp;

#define PTS_UNAVAILABLE -10000000000

TsItemDbMysql::TsItemDbMysql()
{
    dbPort = 3306;
    hasConnected = false;
    oldDatabaseNoPtsField = false;
    if (OsLayer::access("oldDatabaseNoPtsField") == 0) // zero means the file exists.
    {
        oldDatabaseNoPtsField = true;
    }
}

TsItemDbMysql::~TsItemDbMysql()
{
}

int TsItemDbMysql::init(const std::string &host, int port, const std::string &account, const std::string &password, const std::string &database)
{
    std::lock_guard<std::mutex> lck(commonLock);

    dbDatabase = database;
    dbIp = host;
    if (port > 0)
        dbPort = port;
    dbUsername = account;
    dbPassword = password;

    if (connect() != 0)
        return -1;

    hasConnected = true;
    return 0;
}

void TsItemDbMysql::judgeAndReconnect()
{
    if (!hasConnected)
    {
        if (forceReconnect() == 0)
            hasConnected = true;
    }
}

int TsItemDbMysql::connect()
{
    try
    {
        connection.set_option(new mysqlpp::SetCharsetNameOption("utf8"));
        connection.set_option(new mysqlpp::ConnectTimeoutOption(30));
        connection.set_option(new mysqlpp::ReadTimeoutOption(30));
        connection.set_option(new mysqlpp::WriteTimeoutOption(30));
        connection.set_option(new mysqlpp::ReconnectOption(true));

        bool bConnect = connection.connect(dbDatabase.c_str(), dbIp.c_str(), dbUsername.c_str(), dbPassword.c_str(), dbPort);
        if (!bConnect)
        {
            LOG(ERROR) << "connect mysql failed " << connection.error() << " " << dbIp << " " << dbDatabase << " " << dbUsername << " " << dbPassword;
            return -1;
        }
        else
        {
            LOG(INFO) << "connect mysql success!";
        }
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "connect failed reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "connect error , unknown exception";
        return -1;
    }

    return 0;
}

class TsItemDbMysqlRetTrace
{
public:
    TsItemDbMysqlRetTrace(const char *file, int line)
    {
        _file = file;
        _line = line;
        LOG(INFO) << "TsItemDbMysqlRetTrace . enter " << _file << ":" << _line;
    }

    ~TsItemDbMysqlRetTrace()
    {
        LOG(INFO) << "TsItemDbMysqlRetTrace . leave " << _file << ":" << _line;
    }

private:
    const char *_file;
    int _line;
};

int TsItemDbMysql::insertItems(const std::list<TsDbItem> &items)
{
    std::lock_guard<std::mutex> lck(commonLock);
    TsItemDbMysqlRetTrace trace(__FUNCTION__, __LINE__);

    judgeAndReconnect();
    if (items.empty())
    {
        LOG(WARNING) << "empty set ";
        return 0;
    }

    std::string day = getDaytimeString();
    if (currentDayTime != day)
    {
        if (createDayTable(day) == 0)
        {
            LOG(INFO) << "creating table succeed " << day.c_str();
            currentDayTime = day;
        }
        else
        {
            LOG(WARNING) << "creating table failed, maybe exists " << day.c_str();
        }
    }

    int res = -1;
    if (oldDatabaseNoPtsField)
        res = __insertItemsOld(day, items);
    else
        res = __insertItems(day, items);
    if (res == 0)
    {
        currentDayTime = day;
        return 0;
    }
    else
    {
        return -1;
    }

    return -1;
}

int TsItemDbMysql::__insertItems(std::string dayTime, const std::list<TsDbItem> &items)
{
    std::string whole;
    char sql[512];

    sprintf(sql, "INSERT INTO ts_item_info_%s(`hls_id`, `video_address`, `start_time`,"
                 "`start_dts`, `start_pts`,`duration`, `offset`,"
                 "`file_size`, `encode`) "
                 "VALUES ",
            dayTime.c_str());
    whole += sql;

    int count = 0;
    for (auto i = items.begin(); i != items.end(); ++i)
    {
        sprintf(sql, "('%s', '%s', %lld,"
                     "%lld, %lld, %lld, %lld,"
                     "%d, %d)",
                i->hlsId.c_str(), i->filePath.c_str(), i->startTimestamp,
                i->startAppendDts, i->startAppendPts, i->duration, i->startAppendOffset,
                int(i->endAppendOffset - i->startAppendOffset), i->encode);

        if (count > 0)
            whole += ",";

        whole += sql;
        ++count;
    }
    whole += ";";

    try
    {
        mysqlpp::Query query = connection.query();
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

int TsItemDbMysql::__insertItemsOld(std::string dayTime, const std::list<TsDbItem> &items)
{
    std::string whole;
    char sql[512];

    sprintf(sql, "INSERT INTO ts_item_info_%s(`hls_id`, `video_address`, `start_time`,"
                 "`start_dts`, `duration`, `offset`,"
                 "`file_size`, `encode`) "
                 "VALUES ",
            dayTime.c_str());
    whole += sql;

    int count = 0;
    for (auto i = items.begin(); i != items.end(); ++i)
    {
        sprintf(sql, "('%s', '%s', %lld,"
                     "%lld, %lld, %lld,"
                     "%d, %d)",
                i->hlsId.c_str(), i->filePath.c_str(), i->startTimestamp,
                i->startAppendDts, i->duration, i->startAppendOffset,
                int(i->endAppendOffset - i->startAppendOffset), i->encode);

        if (count > 0)
            whole += ",";

        whole += sql;
        ++count;
    }
    whole += ";";

    try
    {
        mysqlpp::Query query = connection.query();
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

int TsItemDbMysql::__getTsSegment(HlsId id, unsigned long long tableRefTime, unsigned long long start, unsigned long long end, std::vector<TsDbItem> &tsItems)
{
    tsItems.clear();

    char numTime[60];
    OsLayer::LocalTime time = OsLayer::convUnixTimeToLocalTime(tableRefTime / 1000);
    sprintf(numTime, "%d%02d%02d", (int)time.year, (int)time.month, (int)time.day);

    char numId[64];
    numId[0] = 0;
    if (id.size() < sizeof(numId) - 2)
        sprintf(numId, "'%s'", id.c_str());
    char numStart[30];
    sprintf(numStart, "%llu", start);
    char numEnd[30];
    sprintf(numEnd, "%llu", end);

    std::string table = "ts_item_info_";
    table += numTime;

    std::string sqlState = "select ";
    sqlState += "`encode`,`video_address`,`start_time`,`start_dts`,`start_pts`, `duration`,`offset`,`file_size` from ";
    sqlState += table;
    sqlState += " where `hls_id` = ";
    sqlState += numId;
    sqlState += " and `start_time` >= ";
    sqlState += numStart;
    sqlState += " ";
    if (end > 0)
    {
        sqlState += "and `start_time` <= ";
        sqlState += numEnd;
    }

    if (end == 0)
    {
        sqlState += " limit 15 ";
    }
    else
    {
        sqlState += " limit 500000 ";
    }

    try
    {
        mysqlpp::Query query = connection.query(sqlState);
        mysqlpp::StoreQueryResult result = query.store();

        for (auto it = result.begin(); it != result.end(); ++it)
        {
            mysqlpp::Row row = *it;
            TsDbItem tsItem;

            if (row[0].is_null() == false)
            {
                tsItem.encode = row[0].conv(mysqlpp::sql_tinyint());
            }
            if (row[1].is_null() == false)
            {
                tsItem.filePath = (const char *)row[1];
            }
            if (row[2].is_null() == false)
            {
                tsItem.startTimestamp = row[2].conv(mysqlpp::sql_bigint());
            }
            if (row[3].is_null() == false)
            {
                tsItem.startAppendDts = row[3].conv(mysqlpp::sql_bigint());
            }
            if (row[4].is_null() == false)
            {
                tsItem.startAppendPts = row[4].conv(mysqlpp::sql_bigint());
            }
            else
            {
                tsItem.startAppendPts = PTS_UNAVAILABLE;
            }
            if (row[5].is_null() == false)
            {
                tsItem.duration = int(row[5]);
            }
            if (row[6].is_null() == false)
            {
                tsItem.startAppendOffset = row[6].conv(mysqlpp::sql_bigint());
            }
            if (row[7].is_null() == false)
            {
                tsItem.endAppendOffset = tsItem.startAppendOffset + int(row[7]);
            }

            tsItems.push_back(tsItem);
        }

        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "select error , unknown exception" << sqlState;
    }

    return -1;
}

int TsItemDbMysql::__getTsSegmentOld(HlsId id, unsigned long long tableRefTime, unsigned long long start, unsigned long long end, std::vector<TsDbItem> &tsItems)
{
    tsItems.clear();

    char numTime[60];
    OsLayer::LocalTime time = OsLayer::convUnixTimeToLocalTime(tableRefTime / 1000);
    sprintf(numTime, "%d%02d%02d", (int)time.year, (int)time.month, (int)time.day);

    char numId[64];
    numId[0] = 0;
    if (id.size() < sizeof(numId) - 2)
        sprintf(numId, "'%s'", id.c_str());
    char numStart[30];
    sprintf(numStart, "%llu", start);
    char numEnd[30];
    sprintf(numEnd, "%llu", end);

    std::string table = "ts_item_info_";
    table += numTime;

    std::string sqlState = "select ";
    sqlState += "`encode`,`video_address`,`start_time`,`start_dts`,`duration`,`offset`,`file_size` from ";
    sqlState += table;
    sqlState += " where `hls_id` = ";
    sqlState += numId;
    sqlState += " and `start_time` >= ";
    sqlState += numStart;
    sqlState += " ";
    if (end > 0)
    {
        sqlState += "and `start_time` <= ";
        sqlState += numEnd;
    }

    if (end == 0)
    {
        sqlState += " limit 15 ";
    }
    else
    {
        sqlState += " limit 500000 ";
    }

    try
    {
        mysqlpp::Query query = connection.query(sqlState);
        mysqlpp::StoreQueryResult result = query.store();

        for (auto it = result.begin(); it != result.end(); ++it)
        {
            mysqlpp::Row row = *it;
            TsDbItem tsItem;

            if (row[0].is_null() == false)
            {
                tsItem.encode = row[0].conv(mysqlpp::sql_tinyint());
            }
            if (row[1].is_null() == false)
            {
                tsItem.filePath = (const char *)row[1];
            }
            if (row[2].is_null() == false)
            {
                tsItem.startTimestamp = row[2].conv(mysqlpp::sql_bigint());
            }
            if (row[3].is_null() == false)
            {
                tsItem.startAppendDts = row[3].conv(mysqlpp::sql_bigint());
            }
            if (row[4].is_null() == false)
            {
                tsItem.duration = int(row[4]);
            }
            if (row[5].is_null() == false)
            {
                tsItem.startAppendOffset = row[5].conv(mysqlpp::sql_bigint());
            }
            if (row[6].is_null() == false)
            {
                tsItem.endAppendOffset = tsItem.startAppendOffset + int(row[6]);
            }
            tsItem.startAppendPts = PTS_UNAVAILABLE;

            tsItems.push_back(tsItem);
        }

        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "select failed " << sqlState << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "select error , unknown exception" << sqlState;
    }

    return -1;
}

unsigned long long getUnixTimeDayStart(unsigned long long time)
{
    // 1666800000 is 2022/10/27 00:00:00
    unsigned long long ret = ((time - 1666800000) / (3600 * 24)) * (3600 * 24) + 1666800000;
    return ret;
}

unsigned long long getUnixTimeDayStartMilliSecond(unsigned long long time)
{
    return getUnixTimeDayStart(time / 1000) * 1000;
}

int TsItemDbMysql::getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem> &tsItems)
{
    std::lock_guard<std::mutex> lck(commonLock);
    TsItemDbMysqlRetTrace trace(__FUNCTION__, __LINE__);

    judgeAndReconnect();
    unsigned long long tsCrossTableTolarate = 1000 * 60 * 8; // 8 minute tolaration when ts segments insert at the 'cross time' like '00:01:03' because the ts segment may insert into a wrong table.
    unsigned long long startTable = start - tsCrossTableTolarate;
    unsigned long long endTable = end + tsCrossTableTolarate;

    bool dbFail = false;
    for (unsigned long long i = getUnixTimeDayStartMilliSecond(startTable); i < endTable; i += 1000 * 3600 * 24)
    {
        std::vector<TsDbItem> tsItemsOne;
        int res = -1;
        if (oldDatabaseNoPtsField)
            res = __getTsSegmentOld(id, i, start, end, tsItemsOne);
        else
            res = __getTsSegment(id, i, start, end, tsItemsOne);
        if (res == 0)
        {
            tsItems.insert(tsItems.end(), tsItemsOne.begin(), tsItemsOne.end());
        }
        else
        {
            // tolarate database failure, try to grasp ts segment in the next day table, just try our best to return available ts segments.
            dbFail = true;
        }
    }

    if (tsItems.size() == 0 && dbFail)
    {
    }

    std::sort(tsItems.begin(), tsItems.end());

    return 0;
}

int TsItemDbMysql::ping()
{
    if (connection.ping())
    {
        LOG(INFO) << "Database server is reachable";
        return 0;
    }
    else
    {
        LOG(ERROR) << "Database server is not reachable";
        return -1;
    }
}

int TsItemDbMysql::forceReconnect()
{
    try
    {
        connection.disconnect();
    }
    catch (const mysqlpp::Exception &er)
    {
        // Catch-all for any other MySQL++ exceptions
        LOG(WARNING) << "connect->disconnect error " << er.what();
    }
    catch (...)
    {
        LOG(WARNING) << "connect->disconnect error, unknown exception";
    }

    LOG(INFO) << "reconnect "
              << " " << dbIp << " " << dbDatabase << " " << dbUsername << " " << dbPassword;
    return connect();
}

int TsItemDbMysql::createDayTable(std::string dayTime)
{
    std::string whole;

    char table[128];
    sprintf(table, "CREATE TABLE `ts_item_info_%s`", dayTime.c_str());
    whole = table;

    whole += "("
             "`hls_id` varchar(36) NOT NULL,"
             "`encode` tinyint DEFAULT NULL,"
             "`video_address` varchar(256) DEFAULT NULL,"
             "`start_time` bigint NOT NULL,"
             "`start_dts` bigint(24) DEFAULT NULL,"
             "`start_pts` bigint(24) DEFAULT NULL,"
             "`duration` int(12) DEFAULT NULL,"
             "`offset` bigint(24) DEFAULT NULL,"
             "`file_size` int(12) DEFAULT NULL,"
             "primary key(`hls_id`,`start_time`)"
             ") ENGINE=InnoDB DEFAULT CHARSET=utf8;";

    try
    {
        mysqlpp::Query query = connection.query();
        query << whole << std::endl;
        query.execute();
        return 0;
    }
    catch (const mysqlpp::BadQuery &error)
    {
        LOG(ERROR) << "creating table failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::BadConversion &error)
    {
        LOG(ERROR) << "creating table failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (const mysqlpp::Exception &error)
    {
        LOG(ERROR) << "creating table failed " << whole << " reason " << error.what();
        return -1;
    }
    catch (...)
    {
        LOG(ERROR) << "creating table error , unknown exception" << whole;
    }

    return -1;
}

std::string TsItemDbMysql::getDaytimeString()
{
    auto localTime = OsLayer::getLocalTime();

    char ret[64];
    sprintf(ret, "%d%02d%02d", int(localTime.year), int(localTime.month), int(localTime.day));
    return ret;
}
