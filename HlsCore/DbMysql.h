#pragma once

#include "mysql++.h"
#include <mutex>

class DbMysqlConnection;
class DbMysql 
{
public:
	DbMysql();

	~DbMysql();

	int init(const std::string& host, int port, const std::string& account, const std::string& password, const std::string& database);
	
private:
	int connect();

    int forceReconnect();   

    void judgeAndReconnect();  

private:
    std::string _dbDatabase;
    std::string _dbIp;
    std::string _dbUsername;
    std::string _dbPassword;
    int _dbPort;
    bool _hasConnected;

    mysqlpp::Connection _connection;
    std::mutex _commonLock;
    friend class DbMysqlConnection;
};

class DbMysqlConnection
{
public:
    DbMysqlConnection(DbMysql* mysql)
    {
        _mysql = mysql;
        _mysql->_commonLock.lock();

        _mysql->judgeAndReconnect();
    }

    ~DbMysqlConnection()
    {
        _mysql->_commonLock.unlock();
    }

    mysqlpp::Connection* getConnection()
    {
        return &_mysql->_connection;
    }

private:
    DbMysql* _mysql;
};