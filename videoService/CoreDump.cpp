#include "glog/logging.h" 
#include "./CoreDump.h"
#include <time.h>

#pragma comment(lib,"Dbghelp.lib")

std::string CoreDump::coreDumpPath = "";

CoreDump::CoreDump()
{

}

CoreDump::~CoreDump()
{

}

void CoreDump::init(std::string dumpPath)
{
	coreDumpPath = dumpPath;
	coreDumpPath += "\\";
	coreDumpPath += getExeName();

	SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER)ApplicationCrashHandler);
	return;
}

std::string CoreDump::getExeName() 
{
	long long pid = (long long)GetCurrentProcessId();

	std::string ret;

	char path[MAX_PATH];
	path[0] = 0;
	char* found = NULL;

	if (GetModuleFileNameA(NULL, path, sizeof(path)) > 0)
	{
		found = ::strrchr(path, '\\');
		if (found != NULL)
		{
			++found;
		}
	}

	if (found == NULL)
		found = "";

	char whole[MAX_PATH];
	sprintf(whole, "%s_%lld", found, pid);
	ret = whole;
	return ret;
}

bool CoreDump::CreateDumpFile(const char* lpstrDumpFilePathName, EXCEPTION_POINTERS *pException)
{
	HANDLE hDumpFile = CreateFileA(lpstrDumpFilePathName, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	
	MINIDUMP_EXCEPTION_INFORMATION dumpInfo;
	dumpInfo.ExceptionPointers = pException;
	dumpInfo.ThreadId = GetCurrentThreadId();
	dumpInfo.ClientPointers = TRUE;

	BOOL ret = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hDumpFile, MiniDumpNormal, &dumpInfo, NULL, NULL);

	CloseHandle(hDumpFile);

	return ret;
}

LONG CoreDump::ApplicationCrashHandler(EXCEPTION_POINTERS *pException)
{
	//FatalAppExit(-1, "*** Unhandled Exception! ***");
	std::string file = CoreDump::coreDumpPath;

	char num[32];
	sprintf(num, "_%lld.dmp", gettimeofday());
	file += num;

	bool ret = CreateDumpFile(file.c_str(), pException);
	LOG(INFO) << "dump to file " << file.c_str() << " " << int(ret);
	return EXCEPTION_EXECUTE_HANDLER;
}

long long CoreDump::gettimeofday()
{
	time_t clock;
	struct tm tm;
	SYSTEMTIME wtm;
	GetLocalTime(&wtm);
	tm.tm_year = wtm.wYear - 1900;
	tm.tm_mon = wtm.wMonth - 1;
	tm.tm_mday = wtm.wDay;
	tm.tm_hour = wtm.wHour;
	tm.tm_min = wtm.wMinute;
	tm.tm_sec = wtm.wSecond;
	tm.tm_isdst = -1;
	clock = mktime(&tm);

	long long ret = clock;
	ret *= 1000;
	ret += wtm.wMilliseconds;
	return ret;
}