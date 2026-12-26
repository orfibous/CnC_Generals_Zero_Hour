// Standalone GameEngine hooks for WWVegas tests, never linked into the game runtime.
#include "always.h"
#include "Common/Debug.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <new>

extern "C" {
char *TheCurrentIgnoreCrashPtr = nullptr;
void DebugLog(const char *format, ...) {
    va_list args; va_start(args, format); std::vfprintf(stderr, format, args); va_end(args);
}
void DebugCrash(const char *format, ...) {
    va_list args; va_start(args, format); std::vfprintf(stderr, format, args); va_end(args); std::abort();
}
void ReleaseCrash(const char *reason) { std::fputs(reason, stderr); std::abort(); }
}
void *createW3DMemPool(const char *, int) { return nullptr; }
void *allocateFromW3DMemPool(void *, int size) { return ::operator new(static_cast<size_t>(size)); }
void *allocateFromW3DMemPool(void *pool, int size, const char *, int) { return allocateFromW3DMemPool(pool, size); }
void freeFromW3DMemPool(void *, void *memory) { ::operator delete(memory); }
void *operator new(size_t size, const char *, int) { return ::operator new(size); }
void operator delete(void *memory, const char *, int) noexcept { ::operator delete(memory); }
void *operator new[](size_t size, const char *, int) { return ::operator new[](size); }
void operator delete[](void *memory, const char *, int) noexcept { ::operator delete[](memory); }
