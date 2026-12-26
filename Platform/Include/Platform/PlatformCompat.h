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

#ifndef __cdecl
#define __cdecl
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
typedef const char *LPCSTR;
typedef char *LPSTR;
typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPWSTR;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef void *HANDLE;
typedef void *HWND;
typedef void *HINSTANCE;
typedef void *HMODULE;
typedef int32_t HRESULT;

#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef INVALID_HANDLE_VALUE
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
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

#ifdef __cplusplus
} // extern "C"
#endif

#endif // Linux / non-Windows
#endif // CNC_PLATFORM_PLATFORMCOMPAT_H
