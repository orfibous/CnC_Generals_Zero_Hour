// Command & Conquer Linux native port — shared platform compatibility.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifndef CNC_PLATFORM_PLATFORMCOMPAT_H
#define CNC_PLATFORM_PLATFORMCOMPAT_H

#if defined(CNC_PLATFORM_LINUX) || !defined(_WIN32)

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <errno.h>

#ifndef __cdecl
#define __cdecl
#endif
#ifndef _cdecl
#define _cdecl
#endif
#ifndef __stdcall
#define __stdcall
#endif
#ifndef __fastcall
#define __fastcall
#endif
#ifndef __thiscall
#define __thiscall
#endif
#ifndef WINAPI
#define WINAPI
#endif
#ifndef CALLBACK
#define CALLBACK
#endif
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef __forceinline
#if defined(__GNUC__) || defined(__clang__)
#define __forceinline inline __attribute__((always_inline))
#else
#define __forceinline inline
#endif
#endif

// A macro, rather than a typedef, also supports "unsigned __int64".
#if !defined(_MSC_VER) && !defined(__int64)
#define __int64 long long
#endif

typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef uint32_t UINT;
typedef int32_t BOOL;
typedef float FLOAT;
typedef const char *LPCSTR;
typedef const char *LPCTSTR;
typedef char *LPSTR;
typedef char *LPTSTR;
typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPWSTR;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef void *HANDLE;
typedef void *HWND;
typedef void *HINSTANCE;
typedef void *HMODULE;
typedef int32_t HRESULT;
typedef intptr_t LPARAM;
typedef uintptr_t WPARAM;
typedef intptr_t LRESULT;
struct EXCEPTION_POINTERS;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef union { struct { DWORD LowPart; LONG HighPart; }; int64_t QuadPart; } LARGE_INTEGER;
typedef union { struct { DWORD LowPart; DWORD HighPart; }; uint64_t QuadPart; } ULARGE_INTEGER;
typedef struct { LONG x, y; } POINT;
typedef struct { LONG left, top, right, bottom; } RECT;
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef _MAX_FNAME
#define _MAX_FNAME 256
#endif
#ifndef _MAX_EXT
#define _MAX_EXT 256
#endif
#ifndef _MAX_DIR
#define _MAX_DIR 256
#endif
#ifndef _MAX_DRIVE
#define _MAX_DRIVE 3
#endif
#define _MAX_PATH MAX_PATH
#include <fcntl.h>
#include <math.h>
#define _finite isfinite
#define _close close
#define _open open
#define _read read
#define _write write
#define _lseek lseek
#define _O_CREAT O_CREAT
#define _O_TRUNC O_TRUNC
#define _O_APPEND O_APPEND
#define _O_TEXT 0
#define _O_BINARY 0
#define _O_RDWR O_RDWR
#define _O_WRONLY O_WRONLY
#define _O_RDONLY O_RDONLY
#define _access access
#define _S_IREAD S_IREAD
#define _S_IWRITE S_IWRITE
#define _stat stat
#define _S_IFDIR S_IFDIR
#define _S_IFREG S_IFREG
#define _isnan isnan
#define __max(a,b) ((a) > (b) ? (a) : (b))
#define __min(a,b) ((a) < (b) ? (a) : (b))


#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef INVALID_HANDLE_VALUE
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#endif
#ifndef VK_RETURN
#define VK_RETURN 0x0D
#endif

#ifdef __cplusplus
static_assert(sizeof(DWORD) == 4, "DWORD must be 32-bit");
static_assert(sizeof(LONG) == 4, "LONG must be 32-bit");
static_assert(sizeof(WORD) == 2, "WORD must be 16-bit");
static_assert(sizeof(BYTE) == 1, "BYTE must be 8-bit");
static_assert(sizeof(int64_t) == 8, "int64_t must be 64-bit");
static_assert(sizeof(long long) == 8, "__int64 requires 64-bit long long");
extern "C" {
#endif

static inline int _wcsicmp(const wchar_t *a, const wchar_t *b) { return wcscasecmp(a, b); }
static inline int _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t n) { return wcsncasecmp(a, b, n); }
static inline int _vsnwprintf(wchar_t *buf, size_t n, const wchar_t *fmt, va_list args) { return vswprintf(buf, n, fmt, args); }
static inline int _wtoi(const wchar_t *s) { return s ? (int)wcstol(s, NULL, 10) : 0; }
static inline int iswascii(unsigned int c) { return c <= 0x7fu; }

static inline char *lstrcpy(char *dst, const char *src) { return strcpy(dst, src); }
static inline char *lstrcat(char *dst, const char *src) { return strcat(dst, src); }
static inline char *lstrcpyn(char *dst, const char *src, int maxlen) {
    if (maxlen <= 0) return dst;
    strncpy(dst, src, (size_t)(maxlen - 1));
    dst[maxlen - 1] = '\0';
    return dst;
}
static inline int lstrlen(const char *s) { return s ? (int)strlen(s) : 0; }
static inline int lstrcmp(const char *a, const char *b) { return strcmp(a, b); }
static inline int lstrcmpi(const char *a, const char *b) { return strcasecmp(a, b); }
static inline void OutputDebugString(LPCSTR s) { if (s) fputs(s, stderr); }

static inline void _splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
    if (drive) drive[0] = '\0';
    if (dir) dir[0] = '\0';
    if (fname) fname[0] = '\0';
    if (ext) ext[0] = '\0';
    if (!path) return;

    const char *p = path;
    if (p[0] && p[1] == ':') {
        if (drive) {
            drive[0] = p[0];
            drive[1] = ':';
            drive[2] = '\0';
        }
        p += 2;
    }

    const char *last_sep = NULL;
    for (const char *c = p; *c; ++c) {
        if (*c == '/' || *c == '\\') {
            last_sep = c;
        }
    }

    const char *base = last_sep ? (last_sep + 1) : p;
    if (dir && last_sep) {
        size_t dlen = (size_t)(last_sep - p + 1);
        if (dlen >= _MAX_DIR) dlen = _MAX_DIR - 1;
        memcpy(dir, p, dlen);
        dir[dlen] = '\0';
    }

    const char *dot = strrchr(base, '.');
    if (dot && dot != base) {
        if (fname) {
            size_t flen = (size_t)(dot - base);
            if (flen >= _MAX_FNAME) flen = _MAX_FNAME - 1;
            memcpy(fname, base, flen);
            fname[flen] = '\0';
        }
        if (ext) {
            strncpy(ext, dot, _MAX_EXT - 1);
            ext[_MAX_EXT - 1] = '\0';
        }
    } else {
        if (fname) {
            strncpy(fname, base, _MAX_FNAME - 1);
            fname[_MAX_FNAME - 1] = '\0';
        }
    }
}

static inline int stricmp(const char *left, const char *right)
{
    return strcasecmp(left, right);
}
static inline int _stricmp(const char *left, const char *right)
{
    return strcasecmp(left, right);
}
static inline int strnicmp(const char *left, const char *right, size_t count)
{
    return strncasecmp(left, right, count);
}
static inline int _strnicmp(const char *left, const char *right, size_t count)
{
    return strncasecmp(left, right, count);
}

#ifndef _snprintf
#define _snprintf snprintf
#endif
#ifndef _vsnprintf
#define _vsnprintf vsnprintf
#endif
#ifndef _strdup
#define _strdup strdup
#endif

// The caller supplies enough storage for digits, an optional sign, and NUL.
// Invalid radices produce an empty string. Null buffers are returned unchanged.
static inline char *CNCPlatformFormatInteger(uintmax_t magnitude, int negative,
                                           char *buffer, int radix)
{
    static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    char reversed[sizeof(uintmax_t) * 8];
    size_t count = 0;
    char *out = buffer;
    if (buffer == NULL) {
        return buffer;
    }
    if (radix < 2 || radix > 36) {
        buffer[0] = '\0';
        return buffer;
    }
    do {
        reversed[count++] = digits[magnitude % (unsigned int)radix];
        magnitude /= (unsigned int)radix;
    } while (magnitude != 0);
    if (negative) {
        *out++ = '-';
    }
    while (count != 0) {
        *out++ = reversed[--count];
    }
    *out = '\0';
    return buffer;
}

static inline char *itoa(int value, char *buffer, int radix)
{
    const int negative = value < 0 && radix == 10;
    const unsigned int bits = (unsigned int)value;
    // Unsigned subtraction handles INT_MIN without signed overflow.
    const unsigned int magnitude = negative ? 0u - bits : bits;
    return CNCPlatformFormatInteger(magnitude, negative, buffer, radix);
}
static inline char *_itoa(int value, char *buffer, int radix)
{
    return itoa(value, buffer, radix);
}

// Uses the host's long width; fixed-width Win32 LONG remains a separate type.
static inline char *ltoa(long value, char *buffer, int radix)
{
    const int negative = value < 0 && radix == 10;
    const unsigned long bits = (unsigned long)value;
    const unsigned long magnitude = negative ? 0ul - bits : bits;
    return CNCPlatformFormatInteger(magnitude, negative, buffer, radix);
}
static inline char *_ltoa(long value, char *buffer, int radix)
{
    return ltoa(value, buffer, radix);
}

static inline char *strlwr(char *text)
{
    if (text != NULL) {
        char *cursor = text;
        for (; *cursor != '\0'; ++cursor) {
            *cursor = (char)tolower((unsigned char)*cursor);
        }
    }
    return text;
}
static inline char *_strlwr(char *text)
{
    return strlwr(text);
}
static inline char *strupr(char *text)
{
    if (text != NULL) {
        char *cursor = text;
        for (; *cursor != '\0'; ++cursor) {
            *cursor = (char)toupper((unsigned char)*cursor);
        }
    }
    return text;
}
static inline char *_strupr(char *text)
{
    return strupr(text);
}

static inline void ZeroMemory(void *destination, size_t length)
{
    memset(destination, 0, length);
}

#define MAX_COMPUTERNAME_LENGTH 255
static inline BOOL GetComputerName(char *buf,DWORD *n) {
    if (!n || !*n || gethostname(buf,*n)!=0) return 0;
    buf[*n-1]=0; *n=(DWORD)strlen(buf); return 1;
}
BOOL CopyFile(const char *src,const char *dst,BOOL failIfExists);
BOOL DeleteFile(const char *path);
BOOL CreateDirectory(const char *path,void *security);

static inline void CopyMemory(void *d, const void *s, size_t n) { memcpy(d, s, n); }
static inline void MoveMemory(void *d, const void *s, size_t n) { memmove(d, s, n); }
static inline DWORD GetModuleFileName(HMODULE module, char *buf, DWORD size) {
    (void)module;
    if (!size) return 0;
    ssize_t n = readlink("/proc/self/exe", buf, size - 1);
    if (n < 0) { buf[0] = 0; return 0; }
    buf[n] = 0; return (DWORD)n;
}
static inline void GetLocalTime(SYSTEMTIME *s) {
    struct timespec ts; struct tm t;
    clock_gettime(CLOCK_REALTIME, &ts); localtime_r(&ts.tv_sec, &t);
    s->wYear=t.tm_year+1900; s->wMonth=t.tm_mon+1; s->wDayOfWeek=t.tm_wday;
    s->wDay=t.tm_mday; s->wHour=t.tm_hour; s->wMinute=t.tm_min;
    s->wSecond=t.tm_sec; s->wMilliseconds=ts.tv_nsec/1000000;
}
static inline void Sleep(DWORD ms) {
    struct timespec ts = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
}

// All timers share a thread-safe epoch established on the first timer call.
// Milliseconds wrap modulo 2^32; counter units are nanoseconds.
uint32_t PlatformGetTimeMs(void);
uint64_t PlatformGetTimeUs(void);
int64_t PlatformGetPerfCounter(void);
int64_t PlatformGetPerfFrequency(void);

static inline DWORD timeGetTime(void)
{
    return PlatformGetTimeMs();
}
static inline DWORD GetTickCount(void)
{
    return PlatformGetTimeMs();
}
static inline BOOL QueryPerformanceCounter(LARGE_INTEGER *lpPerformanceCount)
{
    if (!lpPerformanceCount) return 0;
    lpPerformanceCount->QuadPart = PlatformGetPerfCounter();
    return 1;
}
static inline BOOL QueryPerformanceFrequency(LARGE_INTEGER *lpFrequency)
{
    if (!lpFrequency) return 0;
    lpFrequency->QuadPart = PlatformGetPerfFrequency();
    return 1;
}

#ifdef __cplusplus
} // extern "C"
#endif

#endif // Linux / non-Windows
#endif // CNC_PLATFORM_PLATFORMCOMPAT_H
