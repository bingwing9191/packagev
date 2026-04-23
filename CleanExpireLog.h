#ifndef CLEANEXPIRELOG_H
#define CLEANEXPIRELOG_H

#include <string>
#include <thread>

class CleanExpireLog {
public:
    CleanExpireLog(const std::string& logDirectory, int daysToKeep);
    void init();
    ~CleanExpireLog();

private:
    std::string _logDirectory;
    int _daysToKeep;
    std::thread _thread;
    bool _stopThread;

    void run();
    void deleteOldLogFiles();
    std::tm parseDate(const std::string& dateStr);
};

#endif // CLEANEXPIRELOG_H
