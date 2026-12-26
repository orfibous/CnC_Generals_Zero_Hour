#include "always.h"
#include "bittype.h"
#include "chunkio.h"
#include "wwstring.h"
#include "widestring.h"
#include "RAWFILE.H"
#include "registry.h"
#include "mutex.h"
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
#include "critsection.h"
#endif
#include "thread.h"
#include "realcrc.h"
#include "CRC.H"
#include "LCW.H"
#include "cpudetect.h"
#include "wwdebug.h"
#include "wwprofile.h"
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
#include "FastAllocator.h"
#endif
#include "systimer.h"
#include "TARGA.H"
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
#include "mixfile.h"
#endif
#include "ffactory.h"
#include "sha.h"
#include "blowfish.h"
#include "MPU.H"
#include "MPMATH.H"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr,"Check failed at %s:%d: %s\n",__FILE__,__LINE__,#condition); std::abort(); } } while (false)

static_assert(sizeof(uint32)==4 && sizeof(sint32)==4 && sizeof(DWORD)==4 && sizeof(LONG)==4);
static_assert(sizeof(ChunkHeader)==8 && sizeof(MicroChunkHeader)==2);
static_assert(sizeof(digit)==4);
static_assert(sizeof(TGAHeader)==18 && sizeof(TGA2Footer)==26 && sizeof(TGA2Extension)==495);

struct Environment {
    std::string name, old;
    bool present;
    Environment(const char *key,const char *value) : name(key), present(std::getenv(key)!=nullptr) {
        if (present) old=std::getenv(key);
        if (value) setenv(key,value,1); else unsetenv(key);
    }
    ~Environment() { if (present) setenv(name.c_str(),old.c_str(),1); else unsetenv(name.c_str()); }
};
struct TemporaryDirectory {
    std::string path;
    TemporaryDirectory() {
        char name[]="/tmp/cnc-wwlib-XXXXXX"; char *result=mkdtemp(name); CHECK(result); path=result;
    }
    ~TemporaryDirectory() { std::error_code ec; std::filesystem::remove_all(path,ec); }
};

static void Test_Strings() {
    StringClass string("Hello",true), copy(string);
    CHECK(copy.Compare_No_Case("hELLo")==0);
    copy+=" world"; CHECK(copy=="Hello world"); CHECK(string=="Hello");
    CHECK(string.Format("%s %d %.2f","value",42,1.25)==13);
    CHECK(string=="value 42 1.25");
    std::string long_text(2000,'x'); CHECK(string.Format("%s",long_text.c_str())==2000); CHECK(string.Get_Length()==2000);
    WideStringClass wide(L"Hello",true), wide_copy(wide);
    CHECK(wide_copy.Compare_No_Case(L"hELLo")==0);
    CHECK(wide.Format(L"%ls %d %.2f",L"value",42,1.25)==13); CHECK(wide==L"value 42 1.25");
    std::wstring long_wide(2000,L'\u03a9'); CHECK(wide.Format(L"%ls",long_wide.c_str())==2000);
    CHECK(wide.Get_Length()==2000); CHECK(wide_copy==L"Hello");
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
    CHECK(wide.Convert_From("caf\xc3\xa9")); CHECK(wide==L"caf\u00e9");
    CHECK(string.Copy_Wide(wide)); CHECK(string=="caf\xc3\xa9");
    CHECK(wide.Convert_From("\xf0\x9f\x98\x80")); CHECK(wide==L"\U0001f600");
    CHECK(string.Copy_Wide(wide)); CHECK(string=="\xf0\x9f\x98\x80");
    CHECK(!wide.Convert_From("\xc0\x80")); CHECK(!wide.Convert_From("\xe2\x82"));
#else
    wide.Convert_From("caf\xc3\xa9"); CHECK(wide==L"caf\u00e9");
    wide.Convert_To(string); CHECK(string=="caf\xc3\xa9");
    wide.Convert_From("\xf0\x9f\x98\x80"); CHECK(wide==L"\U0001f600");
    static_cast<const WideStringClass &>(wide).Convert_To(string); CHECK(string=="\xf0\x9f\x98\x80");
    wide.Convert_From("\xc0\x80"); CHECK(wide==L"\U0001f600");
    wide.Convert_From("\xe2\x82"); CHECK(wide==L"\U0001f600");
#endif
    for (int i=0;i<64;++i) { StringClass temporary("temp",true); CHECK(temporary=="temp"); }
}
static void Test_Files(const std::string &directory) {
    namespace fs=std::filesystem;
    fs::create_directories(directory+"/Assets/SubDir");
    const std::string name=directory+"/Assets/SubDir/Test.Bin";
    RawFileClass file(name.c_str()); CHECK(file.Open(FileClass::WRITE));
    ChunkSaveClass save(&file); CHECK(save.Begin_Chunk(0x12345678)); CHECK(save.Begin_Chunk(0x87654321));
    CHECK(save.Begin_Micro_Chunk(7)); const uint32 value=0xabcdef01;
    CHECK(save.Write(&value,sizeof(value))==sizeof(value)); CHECK(save.End_Micro_Chunk()); CHECK(save.End_Chunk()); CHECK(save.End_Chunk());
    file.Close(); CHECK(file.Size()==22);
    std::ifstream bytes(name,std::ios::binary); unsigned char header[8]{}; bytes.read(reinterpret_cast<char *>(header),8);
    const unsigned char expected[]={0x78,0x56,0x34,0x12,14,0,0,0x80}; CHECK(std::memcmp(header,expected,8)==0);
    std::string legacy=name;
    std::transform(legacy.begin(),legacy.end(),legacy.begin(),[](unsigned char c) { return c=='/' ? '\\' : static_cast<char>(std::tolower(c)); });
    RawFileClass input(legacy.c_str()); CHECK(input.Is_Available()); CHECK(input.Open());
    ChunkLoadClass load(&input); CHECK(load.Open_Chunk()); CHECK(load.Cur_Chunk_ID()==0x12345678);
    CHECK(load.Open_Chunk()); CHECK(load.Cur_Chunk_ID()==0x87654321); CHECK(load.Open_Micro_Chunk()); CHECK(load.Cur_Micro_Chunk_ID()==7);
    uint32 actual=0; CHECK(load.Read(&actual,sizeof(actual))==sizeof(actual)); CHECK(actual==value);
    CHECK(load.Close_Micro_Chunk()); CHECK(load.Close_Chunk()); CHECK(load.Close_Chunk()); CHECK(!load.Open_Chunk()); input.Close();
    input.Bias(8,8); CHECK(input.Open()); CHECK(input.Size()==8); CHECK(input.Seek(100,SEEK_SET)==8); CHECK(input.Seek(0,SEEK_SET)==0);
    unsigned char data[20]{}; CHECK(input.Read(data,sizeof(data))==8); CHECK(input.Tell()==8); input.Close();
    input.Bias(0); CHECK(input.Size()==22);
    RawFileClass writable(legacy.c_str()); CHECK(writable.Open(FileClass::READ|FileClass::WRITE)); CHECK(writable.Seek(0,SEEK_END)==22);
    CHECK(writable.Write("!",1)==1); writable.Close(); CHECK(writable.Size()==23); CHECK(writable.Delete()); CHECK(!input.Is_Available());
}
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
static void Test_Mix(const std::string &directory) {
    const std::string payload=directory+"/payload.txt",archive=directory+"/Assets/Runtime.Mix";
    { std::ofstream out(payload); out<<"payload"; }
    { MixFileCreator creator(archive.c_str()); creator.Add_File(payload.c_str(),"Original.Txt"); }
    std::string legacy=archive;
    std::transform(legacy.begin(),legacy.end(),legacy.begin(),[](unsigned char c) { return c=='/' ? '\\':static_cast<char>(std::tolower(c)); });
    SimpleFileFactoryClass raw;
    {
        MixFileFactoryClass mix(legacy.c_str(),&raw); CHECK(mix.Is_Valid());
        FileClass *file=mix.Get_File("original.txt"); CHECK(file); CHECK(file->Open());
        char data[8]{}; CHECK(file->Size()==7); CHECK(file->Read(data,8)==7); CHECK(std::strcmp(data,"payload")==0); mix.Return_File(file);
        CHECK(mix.Build_Internal_Filename_List()); mix.Add_File(payload.c_str(),"Added.Txt"); mix.Flush_Changes();
    }
    MixFileFactoryClass updated(archive.c_str(),&raw); CHECK(updated.Is_Valid());
    DynamicVectorClass<StringClass> names; CHECK(updated.Build_Ordered_Filename_List(names)); CHECK(names.Count()==2);
    FileClass *file=updated.Get_File("added.txt"); CHECK(file); char data[8]{}; CHECK(file->Read(data,8)==7); CHECK(std::strcmp(data,"payload")==0); updated.Return_File(file);
}
#endif
static void Test_Registry(const std::string &directory) {
    std::string path=directory+"/config/registry.ini";
    Environment env("CNC_REGISTRY_PATH",path.c_str());
    CHECK(!RegistryClass::Exists("Software/Test"));
    RegistryClass missing("Software/Test",false); CHECK(!missing.Is_Valid());
    RegistryClass registry("Software\\Test"); CHECK(registry.Is_Valid());
    registry.Set_Int("Integer",-12345); registry.Set_Bool("Flag",true); registry.Set_Float("Float",1.234567f);
    registry.Set_String("Text","hello\n[]= % world");
    const unsigned char binary[]={0,255,1,128}; registry.Set_Bin("Binary",binary,4);
    registry.Set_String(L"Wide",L"\u03a9\u00e9");
    RegistryClass reopened("software/test",false); CHECK(reopened.Is_Valid());
    CHECK(reopened.Get_Int("INTEGER")==-12345); CHECK(reopened.Get_Bool("flag")); CHECK(reopened.Get_Float("Float")==1.234567f);
    StringClass text; reopened.Get_String("Text",text); CHECK(text=="hello\n[]= % world");
    WideStringClass wide; reopened.Get_String(L"Wide",wide); CHECK(wide==L"\u03a9\u00e9");
    unsigned char actual[4]{}; CHECK(reopened.Get_Bin_Size("Binary")==4); reopened.Get_Bin("Binary",actual,4); CHECK(std::memcmp(binary,actual,4)==0);
    CHECK(reopened.Get_Int("missing",7)==7); CHECK(reopened.Get_Float("missing",2.5f)==2.5f);
    char short_text[3]; reopened.Get_String("Text",short_text,sizeof(short_text)); CHECK(std::strcmp(short_text,"he")==0);
    DynamicVectorClass<StringClass> values; reopened.Get_Value_List(values); CHECK(values.Count()==6);
    std::string exported=directory+"/export.ini"; char old_path[]="software/test",new_path[]="software/imported";
    RegistryClass::Save_Registry(exported.c_str(),old_path); RegistryClass::Load_Registry(exported.c_str(),old_path,new_path);
    RegistryClass imported(new_path,false); CHECK(imported.Get_Int("integer")==-12345);
    RegistryClass::Set_Read_Only(true); imported.Set_Int("integer",0); CHECK(imported.Get_Int("integer")==-12345); RegistryClass::Set_Read_Only(false);
    reopened.Delete_Value("Integer"); CHECK(registry.Get_Int("Integer",99)==99);
    registry.Delete_All_Values(); registry.Get_Value_List(values); CHECK(values.Count()==0);
    RegistryClass::Delete_Registry_Tree(new_path); CHECK(!RegistryClass::Exists(new_path));
    Environment no_override("CNC_REGISTRY_PATH",nullptr);
    Environment xdg("XDG_CONFIG_HOME",(directory+"/xdg").c_str());
    RegistryClass defaults("settings"); CHECK(defaults.Is_Valid()); defaults.Set_Int("n",5);
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
    CHECK(std::filesystem::exists(directory+"/xdg/CnCGeneralsZeroHour/registry.ini"));
#else
    CHECK(std::filesystem::exists(directory+"/xdg/CnCGenerals/registry.ini"));
#endif
}
class Worker : public ThreadClass {
public:
    std::atomic<unsigned> count{0};
    Worker() : ThreadClass("wwlib-test") {}
    ~Worker() override { Stop(); }
    void Thread_Function() override { while (running) { ++count; Switch_Thread(); } }
};
static void Test_Threads() {
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
    using TestCriticalSection = FastCriticalSectionClass;
#else
    using TestCriticalSection = CriticalSectionClass;
#endif
    TestCriticalSection fast; CriticalSectionClass critical; MutexClass mutex;
    { CriticalSectionClass::LockClass one(critical),two(critical); }
    { MutexClass::LockClass one(mutex),two(mutex); CHECK(!one.Failed()&&!two.Failed()); }
    int count=0; std::vector<std::thread> threads;
    for (int t=0;t<4;++t) threads.emplace_back([&] { for (int i=0;i<2000;++i) { TestCriticalSection::LockClass lock(fast); ++count; } });
    for (auto &thread:threads) thread.join(); CHECK(count==8000);
    std::atomic<bool> failed{false};
    { MutexClass::LockClass lock(mutex);
      std::thread blocked([&] { MutexClass::LockClass timed(mutex,10); failed=timed.Failed(); }); blocked.join(); }
    CHECK(failed);
    { MutexClass::LockClass available(mutex,0); CHECK(!available.Failed()); }
    Worker worker;
    for (int i=0;i<3;++i) {
        worker.Execute(); CHECK(worker.Is_Running());
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        unsigned before=worker.count;
        while (worker.count==before && std::chrono::steady_clock::now()<deadline) ThreadClass::Switch_Thread();
        CHECK(worker.count>before);
        char name[64]{}; ThreadClass::Get_Thread_By_Index(0,name); CHECK(std::strcmp(name,"wwlib-test")==0);
        worker.Stop(); CHECK(!worker.Is_Running()); CHECK(ThreadClass::Get_Thread_By_Index(0)==0);
    }
}
static void Test_Allocator_And_Profile() {
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
    auto *allocator=FastAllocatorGeneral::Get_Allocator();
    const auto before=allocator->Get_Total_Allocation_Count();
    for (unsigned size : {0u,1u,16u,127u,512u,2048u,5000u}) {
        void *block=allocator->Alloc(size); CHECK(reinterpret_cast<uintptr_t>(block)%alignof(std::max_align_t)==0);
        std::memset(block,0xa5,size);
        block=allocator->Realloc(block,8);
        const auto *bytes=static_cast<unsigned char *>(block);
        for (unsigned i=0;i<std::min(size,8u);++i) CHECK(bytes[i]==0xa5);
        block=allocator->Realloc(block,6000); CHECK(block); CHECK(allocator->Realloc(block,0)==nullptr);
    }
    CHECK(allocator->Get_Total_Allocation_Count()==before);
#endif
    BooleanVectorClass bits(16); bits.Reset(); CHECK(bits.First_True()==-1); CHECK(bits.First_False()==0);
    bits[9]=true; CHECK(bits.First_True()==9); bits.Set(); CHECK(bits.First_False()==-1);
    SysTimeClass timer; timer.Reset(); ThreadClass::Sleep_Ms(2); CHECK(timer.Get()>=1 && timer.Get()<1000);
    WWProfileManager::Reset(); WWProfileManager::Start_Profile("test"); ThreadClass::Sleep_Ms(2); WWProfileManager::Stop_Profile();
    WWProfileManager::Increment_Frame_Counter(); CHECK(WWProfileManager::Get_Frame_Count_Since_Reset()==1);
    auto *iterator=WWProfileManager::Get_Iterator(); iterator->First(); CHECK(!iterator->Is_Done());
    CHECK(iterator->Get_Current_Total_Calls()==1); CHECK(iterator->Get_Current_Total_Time()>0);
    WWProfileManager::Release_Iterator(iterator);
}
static std::string debug_message;
static void Message_Handler(DebugType type,const char *message) { CHECK(type==WWDEBUG_TYPE_INFORMATION); debug_message=message; }
static void Test_Codecs() {
    const unsigned char input[]="123456789";
    CHECK(CRC_Memory(input,9)==0xcbf43926UL); CHECK(CRC_Stringi("MiXeD")==CRC_Stringi("mixed"));
    CHECK(CRC_Memory(input,9)==CRC_Memory(input+4,5,CRC_Memory(input,4)));
    CRCEngine whole,parts; whole(input,9); parts(input,4); parts(input+4,5); CHECK(whole()==parts());
    for (size_t size : {size_t(0),size_t(1),size_t(3),size_t(63),size_t(64),size_t(5000),size_t(70000)}) {
        std::vector<unsigned char> original(size),packed(size+size/63+32),decoded(size+8,0xda);
        for (size_t i=0;i<size;++i) original[i]=(i%300<180) ? 42:static_cast<unsigned char>(i*31);
        int bytes=LCW_Comp(original.data(),packed.data(),static_cast<int>(size)); CHECK(bytes>0);
        CHECK(LCW_Uncomp(packed.data(),decoded.data(),size)==static_cast<int>(size)); CHECK(std::equal(original.begin(),original.end(),decoded.begin()));
        CHECK(decoded[size]==0xda);
    }
    std::string repeating;
    for (int i=0;i<200;++i) repeating+="abcdef";
    std::vector<unsigned char> packed(repeating.size()+64),decoded(repeating.size());
    CHECK(LCW_Comp(repeating.data(),packed.data(),repeating.size())<32);
    CHECK(LCW_Uncomp(packed.data(),decoded.data(),decoded.size())==static_cast<int>(repeating.size()));
    CHECK(std::memcmp(repeating.data(),decoded.data(),decoded.size())==0);
    // Exercise each legacy LCW copy command, including overlapping back references.
    const std::vector<std::vector<unsigned char>> streams={
        {0x83,'a','b','c',0x30,3,0x80},
        {0x83,'a','b','c',0xc3,0,0,0x80},
        {0x83,'a','b','c',0xff,6,0,0,0,0x80}
    };
    for (const auto &stream:streams) {
        unsigned char decoded[10]{}; CHECK(LCW_Uncomp(stream.data(),decoded,9)==9); CHECK(std::memcmp(decoded,"abcabcabc",9)==0);
        CHECK(LCW_Uncomp(stream.data(),decoded,8)==0);
    }
    // Existing cryptographic formats must keep their Win32 results after LP64 conversion.
    SHAEngine sha; sha.Hash("abc",3); unsigned char digest[20]{}; sha.Result(digest); CHECK(std::memcmp(digest,SHA_DIGEST1a,20)==0);
    BlowfishEngine blowfish; unsigned char key[8]{},plain[8]{},encrypted[8]{},decrypted[8]{};
    blowfish.Submit_Key(key,8); CHECK(blowfish.Encrypt(plain,8,encrypted)==8);
    const unsigned char expected[]={0x4e,0xf9,0x97,0x45,0x61,0x98,0xdd,0x78}; CHECK(std::memcmp(encrypted,expected,8)==0);
    CHECK(blowfish.Decrypt(encrypted,8,decrypted)==8); CHECK(std::memcmp(plain,decrypted,8)==0);
    CHECK(CPUDetectClass::Get_Processor_Ticks_Per_Second()>0); CHECK(CPUDetectClass::Get_Inv_Processor_Ticks_Per_Second()>0);
#if defined(__x86_64__)
    CHECK(CPUDetectClass::Has_CPUID_Instruction()); CHECK(std::strlen(CPUDetectClass::Get_Processor_String())>0);
#endif
    unsigned long high=0; CHECK(Get_CPU_Rate(high)>0 || high>0);
    auto old=WWDebug_Install_Message_Handler(Message_Handler); WWDebug_Printf("message %d",42); CHECK(debug_message=="message 42"); WWDebug_Install_Message_Handler(old);
}
int main() {
    TemporaryDirectory directory;
    Test_Strings(); Test_Files(directory.path);
#ifdef CNC_HAVE_WWLIB_EXTENSIONS
    Test_Mix(directory.path);
#endif
    Test_Registry(directory.path); Test_Threads(); Test_Allocator_And_Profile(); Test_Codecs();
    std::puts("WWLib runtime tests passed");
}
