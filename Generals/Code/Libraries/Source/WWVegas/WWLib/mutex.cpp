/*
**	Command & Conquer Generals(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#if !defined(_WIN32)
#include "mutex.h"
#ifndef _WIN32
#include <mutex>
#endif
#include <chrono>
MutexClass::MutexClass(const char *) : handle(new std::recursive_timed_mutex), locked(0) {}
MutexClass::~MutexClass() { assert(!locked); delete static_cast<std::recursive_timed_mutex *>(handle); }
bool MutexClass::Lock(int time)
{
    auto &mutex = *static_cast<std::recursive_timed_mutex *>(handle);
    if (time == WAIT_INFINITE) mutex.lock();
    else if (!mutex.try_lock_for(std::chrono::milliseconds(time))) return false;
    ++locked;
    return true;
}
void MutexClass::Unlock() { assert(locked); --locked; static_cast<std::recursive_timed_mutex *>(handle)->unlock(); }
MutexClass::LockClass::LockClass(MutexClass &m, int time) : mutex(m), failed(!m.Lock(time)) {}
MutexClass::LockClass::~LockClass() { if (!failed) mutex.Unlock(); }
CriticalSectionClass::CriticalSectionClass() : handle(new std::recursive_mutex), locked(0) {}
CriticalSectionClass::~CriticalSectionClass() { assert(!locked); delete static_cast<std::recursive_mutex *>(handle); }
void CriticalSectionClass::Lock() { static_cast<std::recursive_mutex *>(handle)->lock(); ++locked; }
void CriticalSectionClass::Unlock() { assert(locked); --locked; static_cast<std::recursive_mutex *>(handle)->unlock(); }
CriticalSectionClass::LockClass::LockClass(CriticalSectionClass &c) : CriticalSection(c) { c.Lock(); }
CriticalSectionClass::LockClass::~LockClass() { CriticalSection.Unlock(); }

#else


#include "mutex.h"
#include "wwdebug.h"
#include <windows.h>


// ----------------------------------------------------------------------------

MutexClass::MutexClass(const char* name) : handle(NULL), locked(false)
{
	#ifdef _UNIX
		//assert(0);
	#else
		handle=CreateMutex(NULL,false,name);
		WWASSERT(handle);
	#endif
}

MutexClass::~MutexClass()
{
	#ifdef _UNIX
		//assert(0);
	#else
		WWASSERT(!locked); // Can't delete locked mutex!
		CloseHandle(handle);
	#endif
}

bool MutexClass::Lock(int time)
{
	#ifdef _UNIX
		//assert(0);
		return true;
	#else
		int res = WaitForSingleObject(handle,time==WAIT_INFINITE ? INFINITE : time);
		if (res!=WAIT_OBJECT_0) return false;
		locked++;
		return true;
	#endif
}

void MutexClass::Unlock()
{
	#ifdef _UNIX
		//assert(0);
	#else
		WWASSERT(locked);
		int res=ReleaseMutex(handle);
		res;	// silence compiler warnings
		WWASSERT(res);
		locked--;
	#endif
}

// ----------------------------------------------------------------------------

MutexClass::LockClass::LockClass(MutexClass& mutex_,int time) : mutex(mutex_)
{
	failed=!mutex.Lock(time);
}

MutexClass::LockClass::~LockClass()
{
	if (!failed) mutex.Unlock();
}







// ----------------------------------------------------------------------------

CriticalSectionClass::CriticalSectionClass() : handle(NULL), locked(false)
{
	#ifdef _UNIX
		//assert(0);
	#else
		handle=W3DNEWARRAY char[sizeof(CRITICAL_SECTION)];
		InitializeCriticalSection((CRITICAL_SECTION*)handle);
	#endif
}

CriticalSectionClass::~CriticalSectionClass()
{
	#ifdef _UNIX
		//assert(0);
	#else
		WWASSERT(!locked); // Can't delete locked mutex!
		DeleteCriticalSection((CRITICAL_SECTION*)handle);
		delete[] handle;
	#endif
}

void CriticalSectionClass::Lock()
{
	#ifdef _UNIX
		//assert(0);
	#else
		EnterCriticalSection((CRITICAL_SECTION*)handle);
		locked++;
	#endif
}

void CriticalSectionClass::Unlock()
{
	#ifdef _UNIX
		//assert(0);
	#else
		WWASSERT(locked);
		LeaveCriticalSection((CRITICAL_SECTION*)handle);
		locked--;
	#endif
}

// ----------------------------------------------------------------------------

CriticalSectionClass::LockClass::LockClass(CriticalSectionClass& critical_section) : CriticalSection(critical_section)
{
	CriticalSection.Lock();
}

CriticalSectionClass::LockClass::~LockClass()
{
	CriticalSection.Unlock();
}



#endif // _WIN32
