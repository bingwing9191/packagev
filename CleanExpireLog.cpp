#include "glog/logging.h"
#include "CleanExpireLog.h"
#include <iostream>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ctime>
#include <chrono>
#include <sstream>

CleanExpireLog::CleanExpireLog(const std::string& logDirectory, int daysToKeep)
    : _logDirectory(logDirectory), _daysToKeep(daysToKeep), _stopThread(false) {}

void CleanExpireLog::init() {
    _thread = std::thread(&CleanExpireLog::run, this);
}

CleanExpireLog::~CleanExpireLog() {
    _stopThread = true;
    if (_thread.joinable()) {
        _thread.join();
    }
}

void CleanExpireLog::run()
{
    deleteOldLogFiles();
    
    int counter = 0;
    while (!_stopThread)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        counter++;
        if (counter >= 3600 * 12)
        { 
            deleteOldLogFiles();
            counter = 0;
        }
    }
}

void CleanExpireLog::deleteOldLogFiles() {
    time_t now = time(nullptr);
    time_t cutoff = now - (_daysToKeep * 24 * 60 * 60);

    DIR* dir = opendir(_logDirectory.c_str());
    if (dir == nullptr) {
        LOG(ERROR) << "Error opening log directory: " << _logDirectory;
        return;
    }

    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (entry->d_type == DT_REG) {
            std::string filename = entry->d_name;
            if (filename.size() >= 8) { // 检查文件名长度以确保不越界
                std::string dateStr = filename.substr(0, 8);
                std::tm tm = parseDate(dateStr);
                time_t fileTime = mktime(&tm);

                if (fileTime > 0 && fileTime < cutoff) {
                    std::string filePath = _logDirectory + "/" + filename;
                    if (remove(filePath.c_str()) == 0) {
                        LOG(INFO) << "Deleted old log file: " << filePath;
                    } else {
                        LOG(ERROR) << "Error deleting log file: " << filePath;
                    }
                }
            }
        }
    }

    closedir(dir);
}

std::tm CleanExpireLog::parseDate(const std::string& dateStr) {
    std::tm tm = {};
    if (dateStr.size() == 8) {
        tm.tm_year = std::stoi(dateStr.substr(0, 4)) - 1900;
        tm.tm_mon = std::stoi(dateStr.substr(4, 2)) - 1;
        tm.tm_mday = std::stoi(dateStr.substr(6, 2));
        tm.tm_isdst = -1;
    }
    return tm;
}
