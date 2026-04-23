#pragma once

#include <string>

class DbConfig
{
public:
	std::string ip;
	int port;
	std::string database;
	std::string account;
	std::string password;
};

class Config {
public:
	Config();

	int init();

	int getListenPort();

	int getThreadCount();

	std::string getRecordPath();

	DbConfig getDbConifg();

	std::string getRtspUrl();

	int getLocalAnalyseMilli();

	std::string getCoreDumpPath();

	int getCameraId();

    int getVideoEncodeGop();

	// in kbyte.
	int getTsSegmentMaxSizeDb();

	int getMinAnalyseDuration();

	int getPressureTest();

	std::string getLogPath();		 

	int getLogSaveDays();

    int getPrintLog();

	int getSinoSdkNoDataReopenSpan();

private:
	int initLocalConfig();

	static std::string getDefaultLogPath();

private:
	int listenPort;
	int threadCount;
	std::string rtspUrl;
	std::string videoRecordSavePath;
	DbConfig dbConfig;

	int localAnalyseMilli; // for local player
	int cameraId;
	int minAnalyseDuration;
	int videoEncodeGop; // in milli-second .
	int sinoSdkNoDataReopenSpan;

	int tsSegmentMaxSizeDb;
	std::string logPath;
	int logSaveDays;
    int printLog;

	int pressureTest; // pressure test only , don't open this flag when deploying .
};

Config* makeConfigInstance();