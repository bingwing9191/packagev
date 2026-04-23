#pragma once
#include <process.h>
#include <windows.h>

class AutoLock
{
public:
	AutoLock(CRITICAL_SECTION* l)
	{
		lock = l;
		if (lock)
		{
			EnterCriticalSection(lock);			
		}
	}

	~AutoLock()
	{
		if (lock)
		{
			LeaveCriticalSection(lock);
		}
	}

private:
	CRITICAL_SECTION* lock;
};

