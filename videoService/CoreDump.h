#pragma once

#include <string>
#include <windows.h>
#include <Dbghelp.h>

class CoreDump
{
public:
	CoreDump();

	~CoreDump();

	void init(std::string dumpPath);	

private:
	static std::string getExeName();

	static long long gettimeofday();

	static bool CreateDumpFile(const char* lpstrDumpFilePathName, EXCEPTION_POINTERS *pException);

	static LONG ApplicationCrashHandler(EXCEPTION_POINTERS *pException);

private:
	static std::string coreDumpPath;	
};

