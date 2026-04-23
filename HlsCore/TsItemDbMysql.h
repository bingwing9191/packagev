#pragma once

#include "./TsItemDb.h"
#include "mysql++.h"
#include <mutex>

class TsItemDbMysql : public TsItemDb
{
public:
	TsItemDbMysql();

	~TsItemDbMysql();

	virtual int init(const std::string& host, int port, const std::string& account, const std::string& password, const std::string& database);

	virtual int insertItems(const std::list<TsDbItem>& items);

	virtual int getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems);

    virtual int ping(); 
	
private:
	int connect();

    int forceReconnect();

    void judgeAndReconnect();

    int createDayTable(std::string dayTime);

    static std::string getDaytimeString();

    int __insertItems(std::string dayTime, const std::list<TsDbItem>& items);

    int __insertItemsOld(std::string dayTime, const std::list<TsDbItem> &items);

    int __getTsSegment(HlsId id, unsigned long long tableRefTime, unsigned long long start, unsigned long long end, std::vector<TsDbItem> &tsItems);

    int __getTsSegmentOld(HlsId id, unsigned long long tableRefTime, unsigned long long start, unsigned long long end, std::vector<TsDbItem> &tsItems);

private:
    std::string dbDatabase;
    std::string dbIp;
    std::string dbUsername;
    std::string dbPassword;
    int dbPort;
    bool hasConnected;
    bool oldDatabaseNoPtsField;

    mysqlpp::Connection connection;
    std::mutex commonLock;

    std::string currentDayTime;
};

