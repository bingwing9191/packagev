#include "glog/logging.h"
#include "MainHlsService.h"
#include "./Common/Config.h"
#include "./Common/Utility.h"
#include "./CleanExpireLog.h"
#include <stdio.h>
#pragma comment(lib, "glog.lib")

void initLog(const std::string &exeName, const std::string &logPath, bool printLog)
{
    google::InitGoogleLogging(exeName.c_str());

    printf("MainService::initLog %s %s\n", exeName.c_str(), logPath.c_str());
    google::SetLogDestination(google::INFO, logPath.c_str());
	google::SetLogDestination(google::WARNING, logPath.c_str());
	google::SetLogDestination(google::ERROR, logPath.c_str());
    if (printLog)
        google::SetStderrLogging(google::GLOG_INFO);
    else
    {
        // google::SetStderrLogging(google::GLOG_ERROR);
        google::SetStderrLogging(google::GLOG_FATAL);
    }
    FLAGS_colorlogtostderr = true;
}

int main(int argc, char *argv[])
{
    auto config = makeConfigInstance();
    if (config->init() != 0)
    {
        printf("config init failed\n");
        return -1;
    }

    initLog(argv[0], config->getLogPath(), config->getPrintLog() > 0);
    LOG(INFO) << "service ready to start";

    CleanExpireLog cleanExpireLog(config->getLogPath(), config->getLogSaveDays());
    cleanExpireLog.init();

    MainHlsService service;
    int initRes = service.init(config->getListenPort(), config->getThreadCount(), config->getRecordPath(), config->getVideoEncodeGop(), config->getTsSegmentMaxSizeDb(), config->getSinoSdkNoDataReopenSpan());

    if (initRes != 0)
    {
        LOG(ERROR) << "service init failed";
    }

    if (config->getPressureTest() > 0)
    {
        service.ptPressureTest(config->getPressureTest());
        return 0;
    }
    else
    {
        if (initRes != 0)
        {
            return -1;
        }
        LOG(INFO) << "service init succeed";

        service.serve();
        return 0;
    }
}
