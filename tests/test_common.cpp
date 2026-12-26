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
#include <cassert>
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
    assert(isMemoryManagerOfficiallyInited());
    for (int size: {1,7,16,17,31,64,257,4097}) {
        auto *pool=TheMemoryPoolFactory->createMemoryPool("alignment",size,8,8);
        std::vector<void*> blocks;
        for (int i=0;i<20;++i) {
            void *p=pool->allocateBlock("test");
            assert(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
            memset(p,0xab,size); blocks.push_back(p);
        }
        for (void *p:blocks) pool->freeBlock(p);
        TheMemoryPoolFactory->destroyMemoryPool(pool);
        void *p=TheDynamicMemoryAllocator->allocateBytes(size,"test");
        assert(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
        memset(p,0xcd,size); TheDynamicMemoryAllocator->freeBytes(p);
    }
    auto *probe=newInstance(PoolProbe);
    assert(reinterpret_cast<uintptr_t>(probe)%alignof(std::max_align_t)==0);
    probe->deleteInstance();
    void *pool=createW3DMemPool("w3d-test",23);
    void *p=allocateFromW3DMemPool(pool,23);
    assert(reinterpret_cast<uintptr_t>(p)%alignof(std::max_align_t)==0);
    freeFromW3DMemPool(pool,p);
    // Runtime allocations remain independent of engine shutdown.
    auto *runtime=new std::max_align_t[3];
    delete[] runtime;
}

static void testStrings() {
    AsciiString a("hello"); AsciiString copy=a;
    a.concat(" world"); assert(copy=="hello"); assert(a=="hello world");
    a.format("%s %d","value",42); assert(a=="value 42");
    assert(a.compareNoCase("VALUE 42")==0);
    AsciiString tokens("one,two"),token;
    assert(tokens.nextToken(&token,",")); assert(token=="one");
    assert(tokens.nextToken(&token,",")); assert(token=="two");
    UnicodeString u(L"Greek \u03b1"),ucopy=u;
    u.concat(L" test"); assert(ucopy==UnicodeString(L"Greek \u03b1"));
    assert(u.compareNoCase(L"GREEK \u03b1 TEST")==0);
    u.format(L"%ls %d",L"wide",42); assert(u==UnicodeString(L"wide 42"));
    u.format(L"%s / %S / %% / %04d",L"wide","ascii",7);
    assert(u==UnicodeString(L"wide / ascii / % / 0007"));
    u.translate(AsciiString("ascii")); assert(u==UnicodeString(L"ascii"));
    UnicodeString utokens(L"alpha,beta"),utoken;
    assert(utokens.nextToken(&utoken,UnicodeString(L","))); assert(utoken==UnicodeString(L"alpha"));
    assert(utokens.nextToken(&utoken,UnicodeString(L","))); assert(utoken==UnicodeString(L"beta"));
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
        assert(cursor+size<=bytes.size()); memcpy(data,bytes.data()+cursor,size); cursor+=size;
    }
};

static void testCRC() {
    UnicodeString text(L"A\u03a9\U0001f600");
    const std::vector<uint8_t> expected={0x41,0,0xa9,3,0x3d,0xd8,0,0xde};
    assert(UnicodeWire::encode(text.str())==expected);
    assert(UnicodeWire::decode(expected.data(),expected.size())==text.str());
    CaptureSave save;
    save.xferUnicodeString(&text);
    std::vector<uint8_t> disk={4}; disk.insert(disk.end(),expected.begin(),expected.end());
    assert(save.bytes==disk);
    CaptureLoad load; load.bytes=disk;
    UnicodeString loaded; load.xferUnicodeString(&loaded); assert(loaded==text);
    assert(QuotedPrintableToUnicodeString(UnicodeStringToQuotedPrintable(text))==text);
    XferCRC actual,reference,repeat;
    actual.open("unicode"); reference.open("fixture"); repeat.open("repeat");
    actual.xferUnicodeString(&text);
    auto bytes=expected;
    reference.xferUser(bytes.data(),bytes.size());
    repeat.xferUnicodeString(&text);
    assert(actual.getCRC()==reference.getCRC()); assert(actual.getCRC()==repeat.getCRC());
    actual.close(); reference.close(); repeat.close();
    CRC crc; crc.computeCRC("123456789",9); assert(crc.get()==25541);
    CRC split; split.computeCRC("1234",4); split.computeCRC("56789",5); assert(split.get()==crc.get());
}

static void testSystem() {
    assert(CopyProtect::validate()); assert(CopyProtect::isLauncherRunning());
    CriticalSection cs;
    { ScopedCriticalSection first(&cs); ScopedCriticalSection recursive(&cs); }
    int count=0;
    auto increment=[&] { for(int i=0;i<1000;++i) { ScopedCriticalSection lock(&cs); ++count; } };
    std::thread a(increment),b(increment); a.join(); b.join(); assert(count==2000);
    char path[]="/tmp/zh-common-registry-XXXXXX";
    int fd=mkstemp(path); assert(fd>=0); close(fd); unlink(path);
    const char *old=getenv("CNC_REGISTRY_PATH"); std::string saved=old?old:"";
    setenv("CNC_REGISTRY_PATH",path,1);
    {
        RegistryClass registry("SOFTWARE\\Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour");
        assert(registry.Is_Valid());
        registry.Set_String("Language","test-language");
        registry.Set_Int("Version",1234);
        AsciiString value;
        assert(GetStringFromRegistry("","Language",value)); assert(value=="test-language");
        UnsignedInt version=0; assert(GetUnsignedIntFromRegistry("","Version",version)); assert(version==1234);
        assert(!GetStringFromRegistry("","missing",value));
    }
    unlink(path);
    char dir[]="/tmp/zh-common-files-XXXXXX"; assert(mkdtemp(dir));
    const std::string native=std::string(dir)+"/MixedCase.txt";
    auto *file=newInstance(TestLocalFile);
    assert(file->open(native.c_str(),File::WRITE|File::BINARY));
    assert(file->write("test",4)==4); file->close();
    std::string legacy=std::string(dir)+"/mixedcase.TXT";
    std::replace(legacy.begin(),legacy.end(),'/','\\');
    assert(file->open(legacy.c_str(),File::READ|File::BINARY));
    char content[4]; assert(file->read(content,4)==4); assert(memcmp(content,"test",4)==0);
    file->close(); file->deleteInstance(); unlink(native.c_str()); rmdir(dir);
    if(old) setenv("CNC_REGISTRY_PATH",saved.c_str(),1); else unsetenv("CNC_REGISTRY_PATH");
}

int main() {
    initMemoryManager();
    testMemory(); testStrings(); testCRC(); testSystem();
    auto *runtime=new std::max_align_t[3];
    shutdownMemoryManager(); assert(!isMemoryManagerOfficiallyInited());
    delete[] runtime;
}


// MapCache belongs to GameClient and is unavailable in the headless core test.
#include "GameClient/MapUtil.h"
MapCache *TheMapCache=nullptr;
AsciiString MapCache::getMapDir() const { abort(); }
AsciiString MapCache::getUserMapDir() const { abort(); }
