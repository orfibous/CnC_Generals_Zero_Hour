/*
**	Command & Conquer Generals Zero Hour(tm)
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
#include "thread.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
namespace {
struct ThreadRegistry { std::mutex mutex; std::map<unsigned,std::string> names; };
ThreadRegistry &Registry() { static ThreadRegistry registry; return registry; }
}

ThreadClass::ThreadClass(const char *name, ExceptionHandlerType handler)
    : running(false), ExceptionHandler(handler), thread_priority(0)
{
    std::snprintf(ThreadName, sizeof(ThreadName), "%s", name ? name : "No name");
}
ThreadClass::~ThreadClass() { Stop(); }
void ThreadClass::Internal_Thread_Function(void *parameters)
{
    auto *self = static_cast<ThreadClass *>(parameters);
    self->ThreadID = _Get_Current_Thread_ID();
    { std::lock_guard<std::mutex> lock(Registry().mutex); Registry().names[self->ThreadID]=self->ThreadName; }
    self->Thread_Function();
    { std::lock_guard<std::mutex> lock(Registry().mutex); Registry().names.erase(self->ThreadID); }
    self->ThreadID = 0;
    self->running = false;
    self->active = false;
}
void ThreadClass::Execute()
{
    assert(!active);
    if (active) return;
    if (worker.joinable()) worker.join();
    running = true;
    active = true;
    try { worker = std::thread(&Internal_Thread_Function, this); }
    catch (...) { running = false; active = false; throw; }
}
void ThreadClass::Stop(unsigned)
{
    // Cooperative cancellation: forcibly terminating a C++ thread would strand locks.
    running = false;
    if (worker.joinable() && worker.get_id() != std::this_thread::get_id()) worker.join();
}
void ThreadClass::Set_Priority(int priority) { thread_priority = priority; }
void ThreadClass::Sleep_Ms(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void ThreadClass::Switch_Thread() { std::this_thread::yield(); }
unsigned ThreadClass::_Get_Current_Thread_ID()
{
    return static_cast<unsigned>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
}
bool ThreadClass::Is_Running() { return active.load(); }
int ThreadClass::Get_Thread_By_Index(int index, char *name) {
    std::lock_guard<std::mutex> lock(Registry().mutex);
    if (index<0 || static_cast<size_t>(index)>=Registry().names.size()) return 0;
    auto entry=Registry().names.begin(); std::advance(entry,index);
    if (name) std::strcpy(name,entry->second.c_str());
    return static_cast<int>(entry->first);
}

#else


#define _WIN32_WINNT 0x0400

#include "thread.h"
#include "Except.h"
#include "wwdebug.h"
#include <process.h>
#include <windows.h>
#ifdef _MSC_VER
#pragma warning ( push )
#endif
#ifdef _MSC_VER
#pragma warning ( disable : 4201 )
#endif
#include "systimer.h"
#ifdef _MSC_VER
#pragma warning ( pop )
#endif


ThreadClass::ThreadClass(const char *thread_name, ExceptionHandlerType exception_handler) : handle(0), running(false), thread_priority(0)
{
	if (thread_name) {
		assert(strlen(thread_name) < sizeof(ThreadName) - 1);
		strcpy(ThreadName, thread_name);
	} else {
		strcpy(ThreadName, "No name");;
	}

	ExceptionHandler = exception_handler;
}

ThreadClass::~ThreadClass()
{
	Stop();
}

void __cdecl ThreadClass::Internal_Thread_Function(void* params)
{
	ThreadClass* tc=reinterpret_cast<ThreadClass*>(params);
	tc->running=true;
	tc->ThreadID = GetCurrentThreadId();

#ifdef _WIN32
	Register_Thread_ID(tc->ThreadID, tc->ThreadName);

	if (tc->ExceptionHandler != NULL) {
		__try {
			tc->Thread_Function();
		} __except(tc->ExceptionHandler(GetExceptionCode(), GetExceptionInformation())) {};
	} else {
		tc->Thread_Function();
	}

#else //_WIN32
	tc->Thread_Function();
#endif //_WIN32

#ifdef _WIN32
	Unregister_Thread_ID(tc->ThreadID, tc->ThreadName);
#endif // _WIN32
	tc->handle=0;
	tc->ThreadID = 0;
}

void ThreadClass::Execute()
{
	WWASSERT(!handle);	// Only one thread at a time!
	#ifdef _UNIX
		// assert(0);
		return;
	#else
		handle=_beginthread(&Internal_Thread_Function,0,this);
		SetThreadPriority((HANDLE)handle,THREAD_PRIORITY_NORMAL+thread_priority);
		WWDEBUG_SAY(("ThreadClass::Execute: Started thread %s, thread ID is %X\n", ThreadName, handle));
	#endif
}

void ThreadClass::Set_Priority(int priority)
{
	#ifdef _UNIX
		// assert(0);
		return;
	#else
		thread_priority=priority;
		if (handle) SetThreadPriority((HANDLE)handle,THREAD_PRIORITY_NORMAL+thread_priority);
	#endif
}

void ThreadClass::Stop(unsigned ms)
{
	#ifdef _UNIX
		// assert(0);
		return;
	#else
		running=false;
		unsigned time=TIMEGETTIME();
		while (handle) {
			if ((TIMEGETTIME()-time)>ms) {
				int res=TerminateThread((HANDLE)handle,0);
				res;	// just to silence compiler warnings
				WWASSERT(res);	// Thread still not killed!
				handle=0;
			}
			Sleep(0);
		}
	#endif
}

void ThreadClass::Sleep_Ms(unsigned ms)
{
	Sleep(ms);
}

#ifndef _UNIX
HANDLE test_event = ::CreateEvent (NULL, FALSE, FALSE, "");
#endif

void ThreadClass::Switch_Thread()
{
	#ifdef _UNIX
		return;
	#else
		//	::SwitchToThread ();
		::WaitForSingleObject (test_event, 1);
		//	Sleep(1);	// Note! Parameter can not be 0 (or the thread switch doesn't occur)
	#endif
}

// Return calling thread's unique thread id
unsigned ThreadClass::_Get_Current_Thread_ID()
{
	#ifdef _UNIX
		return 0;
	#else
		return GetCurrentThreadId();
	#endif
}

bool ThreadClass::Is_Running()
{
	return !!handle;
}
#endif // _WIN32
