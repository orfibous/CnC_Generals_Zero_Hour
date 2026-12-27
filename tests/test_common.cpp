// Standalone Common tests: no assets, renderer, or simulation runtime required.
#include "PreRTS.h"
#include "Common/CriticalSection.h"
#include "Common/CopyProtection.h"
#include "Common/XferCRC.h"
#include "Common/UnicodeWire.h"
#include "Common/crc.h"
#include "Common/Registry.h"
#include "Common/XferSave.h"
#include "Common/XferLoad.h"
#include "Common/QuotedPrintable.h"
#include "Common/LocalFile.h"
#include "WWLib/registry.h"
#include "WWDownload/Registry.h"
#include <cstdio>
#include <cstdlib>
#define TEST_ASSERT(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "TEST_ASSERT failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (false)
#include <thread>
#include <filesystem>

// The full runtime supplies these hooks; tests use small bounded pools.

void userMemoryManagerGetDmaParms(Int *count,const PoolInitRec **parms) {
    static const PoolInitRec pools[]={{"test16",16,32,16},{"test64",64,32,16},{"test256",256,32,16}};
    *count=3; *parms=pools;
}
void userMemoryManagerInitPools() {}
void userMemoryAdjustPoolSize(const char*,Int& initial,Int& overflow) {
    if (initial<=0) initial=8;
    if (overflow<=0) overflow=8;
}

class PoolProbe : public MemoryPoolObject {
    MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(PoolProbe,"PoolProbe",8,8)
public:
    alignas(std::max_align_t) unsigned char storage[17]{};
};
PoolProbe::~PoolProbe() = default;

class TestLocalFile : public LocalFile {
    MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(TestLocalFile,"TestLocalFile",8,8)
};
TestLocalFile::~TestLocalFile() = default;

extern void *createW3DMemPool(const char*,int);
extern void *allocateFromW3DMemPool(void*,int);
extern void freeFromW3DMemPool(void*,void*);

static void testMemory() {
    TEST_ASSERT(isMemoryManagerOfficiallyInited());
    for (int size: {1,7,16,17,31,64,257,4097}) {
        auto *pool=TheMemoryPoolFactory->createMemoryPool("alignment",size,8,8);
        std::vector<void*> blocks;
        for (int i=0;i<20;++i) {
            void *p=pool->allocateBlock("test");
            TEST_ASSERT(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
            memset(p,0xab,size); blocks.push_back(p);
        }
        for (void *p:blocks) pool->freeBlock(p);
        TheMemoryPoolFactory->destroyMemoryPool(pool);
        void *p=TheDynamicMemoryAllocator->allocateBytes(size,"test");
        TEST_ASSERT(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
        memset(p,0xcd,size); TheDynamicMemoryAllocator->freeBytes(p);
    }
    auto *probe=newInstance(PoolProbe);
    TEST_ASSERT(reinterpret_cast<uintptr_t>(probe)%alignof(std::max_align_t)==0);
    probe->deleteInstance();
    void *pool=createW3DMemPool("w3d-test",23);
    void *p=allocateFromW3DMemPool(pool,23);
    TEST_ASSERT(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
    freeFromW3DMemPool(pool,p);
    // Runtime allocations remain independent of engine shutdown.
    auto *runtime=new std::max_align_t[3];
    delete[] runtime;
}

static void testStrings() {
    AsciiString a("hello"); AsciiString copy=a;
    a.concat(" world"); TEST_ASSERT(copy=="hello"); TEST_ASSERT(a=="hello world");
    a.format("%s %d","value",42); TEST_ASSERT(a=="value 42");
    TEST_ASSERT(a.compareNoCase("VALUE 42")==0);
    AsciiString tokens("one,two"),token;
    TEST_ASSERT(tokens.nextToken(&token,",")); TEST_ASSERT(token=="one");
    TEST_ASSERT(tokens.nextToken(&token,",")); TEST_ASSERT(token=="two");
    UnicodeString u(L"Greek \u03b1"),ucopy=u;
    u.concat(L" test"); TEST_ASSERT(ucopy==UnicodeString(L"Greek \u03b1"));
    TEST_ASSERT(u.compareNoCase(L"GREEK \u03b1 TEST")==0);
    u.format(L"%ls %d",L"wide",42); TEST_ASSERT(u==UnicodeString(L"wide 42"));
    u.format(L"%s / %S / %% / %04d",L"wide","ascii",7);
    TEST_ASSERT(u==UnicodeString(L"wide / ascii / % / 0007"));
    u.translate(AsciiString("ascii")); TEST_ASSERT(u==UnicodeString(L"ascii"));
    UnicodeString utokens(L"alpha,beta"),utoken;
    TEST_ASSERT(utokens.nextToken(&utoken,UnicodeString(L","))); TEST_ASSERT(utoken==UnicodeString(L"alpha"));
    TEST_ASSERT(utokens.nextToken(&utoken,UnicodeString(L","))); TEST_ASSERT(utoken==UnicodeString(L"beta"));
}

class CaptureSave : public XferSave {
public:
    std::vector<uint8_t> bytes;
    void xferImplementation(void *data,Int size) override {
        auto *p=static_cast<uint8_t*>(data); bytes.insert(bytes.end(),p,p+size);
    }
};
class CaptureLoad : public XferLoad {
public:
    std::vector<uint8_t> bytes;
    size_t cursor=0;
    void xferImplementation(void *data,Int size) override {
        TEST_ASSERT(cursor+size<=bytes.size()); memcpy(data,bytes.data()+cursor,size); cursor+=size;
    }
};

static void testCRC() {
    UnicodeString text(L"A\u03a9\U0001f600");
    const std::vector<uint8_t> expected={0x41,0,0xa9,3,0x3d,0xd8,0,0xde};
    TEST_ASSERT(UnicodeWire::encode(text.str())==expected);
    TEST_ASSERT(UnicodeWire::decode(expected.data(),expected.size())==text.str());
    CaptureSave save;
    save.xferUnicodeString(&text);
    std::vector<uint8_t> disk={4}; disk.insert(disk.end(),expected.begin(),expected.end());
    TEST_ASSERT(save.bytes==disk);
    CaptureLoad load; load.bytes=disk;
    UnicodeString loaded; load.xferUnicodeString(&loaded); TEST_ASSERT(loaded==text);
    TEST_ASSERT(QuotedPrintableToUnicodeString(UnicodeStringToQuotedPrintable(text))==text);
    XferCRC actual,reference,repeat;
    actual.open("unicode"); reference.open("fixture"); repeat.open("repeat");
    actual.xferUnicodeString(&text);
    auto bytes=expected;
    reference.xferUser(bytes.data(),bytes.size());
    repeat.xferUnicodeString(&text);
    TEST_ASSERT(actual.getCRC()==reference.getCRC()); TEST_ASSERT(actual.getCRC()==repeat.getCRC());
    actual.close(); reference.close(); repeat.close();
    CRC crc; crc.computeCRC("123456789",9); TEST_ASSERT(crc.get()==25541);
    CRC split; split.computeCRC("1234",4); split.computeCRC("56789",5); TEST_ASSERT(split.get()==crc.get());
}

static void testSystem() {
#ifdef DO_COPY_PROTECTION
    TEST_ASSERT(CopyProtect::validate()); TEST_ASSERT(CopyProtect::isLauncherRunning());
#endif
    CriticalSection cs;
    { ScopedCriticalSection first(&cs); ScopedCriticalSection recursive(&cs); }
    int count=0;
    auto increment=[&] { for(int i=0;i<1000;++i) { ScopedCriticalSection lock(&cs); ++count; } };
    std::thread a(increment),b(increment); a.join(); b.join(); TEST_ASSERT(count==2000);
    char path[]="/tmp/zh-common-registry-XXXXXX";
    int fd=mkstemp(path); TEST_ASSERT(fd>=0); close(fd); unlink(path);
    const char *old=getenv("CNC_REGISTRY_PATH"); std::string saved=old?old:"";
    setenv("CNC_REGISTRY_PATH",path,1);
    {
#ifdef CNC_TEST_GENERALS
        RegistryClass registry("SOFTWARE\\Electronic Arts\\EA Games\\Generals");
#else
        RegistryClass registry("SOFTWARE\\Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour");
#endif
        TEST_ASSERT(registry.Is_Valid());
        registry.Set_String("Language","test-language");
        registry.Set_Int("Version",1234);
        AsciiString value;
        TEST_ASSERT(GetStringFromRegistry("","Language",value)); TEST_ASSERT(value=="test-language");
        UnsignedInt version=0; TEST_ASSERT(GetUnsignedIntFromRegistry(AsciiString(""),AsciiString("Version"),version)); TEST_ASSERT(version==1234);
        TEST_ASSERT(!GetStringFromRegistry("","missing",value));
    }
    TEST_ASSERT(SetStringInRegistry(std::string(""), std::string("Language"), std::string("changed-language")));
    TEST_ASSERT(SetUnsignedIntInRegistry(std::string(""), std::string("Version"), UINT32_MAX));
    std::string language;
    unsigned int storedVersion = 0;
    TEST_ASSERT(GetStringFromRegistry(std::string(""), std::string("Language"), language));
    TEST_ASSERT(language == "changed-language");
    TEST_ASSERT(GetUnsignedIntFromRegistry(std::string(""), std::string("Version"), storedVersion));
    TEST_ASSERT(storedVersion == UINT32_MAX);
    unlink(path);
#ifdef CNC_TEST_GENERALS
    // Base and Zero Hour must keep separate XDG registry files. The explicit
    // CNC_REGISTRY_PATH override above must continue to take precedence.
    char xdgDir[] = "/tmp/gen-common-xdg-XXXXXX";
    TEST_ASSERT(mkdtemp(xdgDir));
    const char *oldConfig = getenv("XDG_CONFIG_HOME");
    const bool hadConfig = oldConfig != nullptr;
    const std::string savedConfig = oldConfig ? oldConfig : "";
    setenv("XDG_CONFIG_HOME", xdgDir, 1);
    TEST_ASSERT(SetStringInRegistry(std::string(""), std::string("Language"), std::string("override")));
    TEST_ASSERT(!std::filesystem::exists(std::filesystem::path(xdgDir) / "CnCGenerals/registry.ini"));
    unlink(path);
    unsetenv("CNC_REGISTRY_PATH");
    TEST_ASSERT(SetStringInRegistry(std::string(""), std::string("Language"), std::string("xdg-language")));
    TEST_ASSERT(std::filesystem::exists(std::filesystem::path(xdgDir) / "CnCGenerals/registry.ini"));
    TEST_ASSERT(!std::filesystem::exists(std::filesystem::path(xdgDir) / "CnCGeneralsZeroHour/registry.ini"));
    TEST_ASSERT(GetStringFromRegistry(std::string(""), std::string("Language"), language));
    TEST_ASSERT(language == "xdg-language");
    std::filesystem::remove_all(xdgDir);
    if (hadConfig) setenv("XDG_CONFIG_HOME", savedConfig.c_str(), 1); else unsetenv("XDG_CONFIG_HOME");
    setenv("CNC_REGISTRY_PATH", path, 1);
#endif
    char dir[]="/tmp/zh-common-files-XXXXXX"; TEST_ASSERT(mkdtemp(dir));
    const std::string native=std::string(dir)+"/MixedCase.txt";
    auto *file=newInstance(TestLocalFile);
    TEST_ASSERT(file->open(native.c_str(),File::WRITE|File::BINARY));
    TEST_ASSERT(file->write("test",4)==4); file->close();
    std::string legacy=std::string(dir)+"/mixedcase.TXT";
    std::replace(legacy.begin(),legacy.end(),'/','\\');
    TEST_ASSERT(file->open(legacy.c_str(),File::READ|File::BINARY));
    char content[4]; TEST_ASSERT(file->read(content,4)==4); TEST_ASSERT(memcmp(content,"test",4)==0);
    file->close(); file->deleteInstance(); unlink(native.c_str()); rmdir(dir);
    if(old) setenv("CNC_REGISTRY_PATH",saved.c_str(),1); else unsetenv("CNC_REGISTRY_PATH");
}

int main() {
    initMemoryManager();
    testMemory(); testStrings(); testCRC(); testSystem();
    auto *runtime=new std::max_align_t[3];
    shutdownMemoryManager(); TEST_ASSERT(!isMemoryManagerOfficiallyInited());
    delete[] runtime;
}


// MapCache belongs to GameClient and is unavailable in the headless core test.
#include "GameClient/MapUtil.h"
MapCache *TheMapCache=nullptr;
AsciiString MapCache::getMapDir() const { abort(); }
AsciiString MapCache::getUserMapDir() const { abort(); }
