#include "./Config.h"
#include "./Utility.h"
#include "../json/json.h"
#include <fstream>
#include <stdio.h>
#include <stdlib.h>

Config::Config()
{
	listenPort = 0;
	threadCount = 0;
	dbConfig.port = 0;
	localAnalyseMilli = 500;
	cameraId = 0;
	tsSegmentMaxSizeDb = 0;
	minAnalyseDuration = 0;
	videoEncodeGop = 1000;
	sinoSdkNoDataReopenSpan = 60 * 1;
	pressureTest = 0;
	printLog = 1;
	logSaveDays = 14;
}

std::string Config::getRecordPath()
{
	return videoRecordSavePath;
}

Config *makeConfigInstance()
{
	static Config config;
	return &config;
}

int Config::init()
{
	if (initLocalConfig() != 0)
	{
		printf("initLocalConfig( failed\n");
		return -1;
	}

	return 0;
}

std::string Config::getDefaultLogPath()
{
	std::string path = getWorkPath();
	auto slash = OsLayer::getPathSlash();
	path += slash;
	path += "log";
	path += slash; // it is a must for glog to added at the "/" at the tail of the path, or else glog won't write any data into log .

	return path;
}

int Config::initLocalConfig()
{
	std::string path = getWorkPath();
	path += OsLayer::getPathSlash();
	path += "config.json";

	Json::Reader reader;
	Json::Value root;

	std::ifstream is;
	is.open(path.c_str(), std::ios::binary);
	if (reader.parse(is, root, false))
	{
		listenPort = root.get("ListenPort", 0).asInt();
		threadCount = root.get("ThreadCount", 0).asInt();

		rtspUrl = root.get("RtspUrl", "").asString();
		videoRecordSavePath = root.get("VideoRecordSavePath", "").asString();
		dbConfig.ip = root.get("DbIp", "").asString();
		dbConfig.port = root.get("DbPort", 1433).asInt();
		dbConfig.database = root.get("DbDatabase", "").asString();
		dbConfig.account = root.get("DbAccount", "").asString();
		dbConfig.password = root.get("DbPassword", "").asString();
		cameraId = root.get("CameraId", 11).asInt();
		tsSegmentMaxSizeDb = root.get("TsSegmentMaxSizeDb", 0).asInt();
		minAnalyseDuration = root.get("MinAnalyseDuration", 0).asInt();
		videoEncodeGop = root.get("VideoEncodeGop", 0).asInt();
		sinoSdkNoDataReopenSpan = root.get("SinoSdkNoDataReopenSpan", 0).asInt();
		pressureTest = root.get("PressureTest", 0).asInt();
		logPath = root.get("LogPath", "").asString();
		logSaveDays = root.get("LogSaveDays", 14).asInt();
		printLog = root.get("PrintLog", 1).asInt();

		is.close();

		if (logPath.empty())
		{
			logPath = getDefaultLogPath();
		}

		return 0;
	}
	else
	{
		printf("json reader.parse\n");
	}

	is.close();

	return -1;
}

int Config::getListenPort()
{
	return listenPort;
}

int Config::getThreadCount()
{
	return threadCount;
}

DbConfig Config::getDbConifg()
{
	return dbConfig;
}

std::string Config::getRtspUrl()
{
	return rtspUrl;
}

std::string Config::getCoreDumpPath()
{
	return "./coreDump";
}

int Config::getLocalAnalyseMilli()
{
	return localAnalyseMilli;
}

int Config::getCameraId()
{
	return cameraId;
}

int Config::getTsSegmentMaxSizeDb()
{
	return tsSegmentMaxSizeDb;
}

int Config::getMinAnalyseDuration()
{
	return minAnalyseDuration;
}

std::string Config::getLogPath()
{
	return logPath;
}

int Config::getLogSaveDays()
{
	return logSaveDays;
}

int Config::getVideoEncodeGop()
{
	return videoEncodeGop;
}

int Config::getPressureTest()
{
	return pressureTest;
}

int Config::getPrintLog()
{
	return printLog;
}

int Config::getSinoSdkNoDataReopenSpan()
{
	return sinoSdkNoDataReopenSpan;
}