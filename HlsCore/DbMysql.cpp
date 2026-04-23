#include "glog/logging.h"
#include "./DbMysql.h"
#include "mysql++.h"
#include <string>
#include <iostream>
#include <algorithm>

using namespace mysqlpp;

DbMysql::DbMysql()
{
    _dbPort = 3306;
    _hasConnected = false;
}

DbMysql::~DbMysql()
{
}

int DbMysql::init(const std::string &host, int port, const std::string &account, const std::string &password, const std::string &database)
{
    std::lock_guard<std::mutex> lck(_commonLock);
    
    _dbDatabase = database;
    _dbIp = host;
    if (port > 0)
        _dbPort = port;
    _dbUsername = account;
    _dbPassword = password;

    if (connect() != 0)
        return -1;

    _hasConnected = true;
    return 0;
}

void DbMysql::judgeAndReconnect()
{
    if (!_hasConnected)
    {
        if (forceReconnect() == 0)
            _hasConnected = true;
    }
}

int DbMysql::connect()
{
    try
    {
        _connection.set_option(new mysqlpp::SetCharsetNameOption("utf8"));
        _connection.set_option(new mysqlpp::ConnectTimeoutOption(30));
        _connection.set_option(new mysqlpp::ReadTimeoutOption(30));
        _connection.set_option(new mysqlpp::WriteTimeoutOption(30));
        _connection.set_option(new mysqlpp::ReconnectOption(true));

        bool bConnect = _connection.connect(_dbDatabase.c_str(), _dbIp.c_str(), _dbUsername.c_str(), _dbPassword.c_str(), _dbPort);
        if (!bConnect)
        {
            LOG(ERROR) << "connect mysql failed " << _connection.error() << " " << _dbIp << " " << _dbDatabase << " " << _dbUsername << " " << _dbPassword;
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


int DbMysql::forceReconnect()
{
    try
    {
        _connection.disconnect();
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

    LOG(INFO) << "reconnect " << " " << _dbIp << " " << _dbDatabase << " " << _dbUsername << " " << _dbPassword;
    return connect();
}