#pragma once

#include <Windows.h>
#include "./TsItemDb.h"

class TsItemDbSqlServer : public TsItemDb
{
public:
	TsItemDbSqlServer();

	~TsItemDbSqlServer();

	virtual int init(const std::string& host, int port, const std::string& account, const std::string& password, const std::string& database);

	virtual int insertItems(const std::list<TsDbItem>& items);

	virtual int getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems);

	virtual int ping();
	
private:
	int connect();

	static std::string getDaytimeString();

	int createDayTable(std::string dayTime);

	int __insertItems(std::string dayTime, const std::list<TsDbItem>& items);

	int __getTsSegment(HlsId id, unsigned long long start, unsigned long long end, std::vector<TsDbItem>& tsItems);

	void forceReconnect();

	static SYSTEMTIME timestampToSystemtime(unsigned long long timestamp);

private:
	std::string currentDayTime;
	std::string connUrl;
};

