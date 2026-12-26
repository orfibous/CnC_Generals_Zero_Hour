#include "always.h"
#include "pointerremap.h"
#include "persist.h"
#include "persistfactory.h"
#include "saveload.h"
#include "saveloadsubsystem.h"
#include "definition.h"
#include "definitionmgr.h"
#include "parameter.h"
#include "simpleparameter.h"
#include "chunkio.h"
#include "RAWFILE.H"
#include "mathutil.h"
#include "miscutil.h"
#include "wwmath.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <unistd.h>
#include <sys/stat.h>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); std::abort(); } } while(false)
struct TemporaryDirectory {
    std::string path;
    TemporaryDirectory() { char pattern[]="/tmp/cnc-wwsaveload-XXXXXX"; char *dir=mkdtemp(pattern); CHECK(dir); path=dir; }
    ~TemporaryDirectory() { std::filesystem::remove_all(path); }
};

static void pointer_remapping() {
    static_assert(sizeof(void*)==8);
    PointerRemapClass remap;
    int a=1,b=2,c=3;
    void *first=reinterpret_cast<void*>(uintptr_t{0x0000000112345678});
    void *second=reinterpret_cast<void*>(uintptr_t{0x0000000212345678});
    void *third=reinterpret_cast<void*>(uintptr_t{0x0000000312345678});
    void *p=second,*q=first,*r=third,*duplicate=first;
    remap.Register_Pointer(third,&c); remap.Register_Pointer(first,&a); remap.Register_Pointer(second,&b);
    remap.Request_Pointer_Remap(&p); remap.Request_Pointer_Remap(&q); remap.Request_Pointer_Remap(&r); remap.Request_Pointer_Remap(&duplicate);
    remap.Process(); CHECK(p==&b && q==&a && r==&c && duplicate==&a); remap.Reset();
    auto *ref=NEW_REF(RefCountClass,()); RefCountClass *refptr=reinterpret_cast<RefCountClass*>(uintptr_t{0x0000000412345678});
    remap.Register_Pointer(refptr,ref); remap.Request_Ref_Counted_Pointer_Remap(&refptr); remap.Process();
    CHECK(refptr==ref && ref->Num_Refs()==2); refptr->Release_Ref(); ref->Release_Ref(); remap.Reset();
}

class Record : public PersistClass {
public:
    int32_t value=0;
    void *peer=nullptr;
    bool post_loaded=false;
    const PersistFactoryClass &Get_Factory() const override;
    bool Save(ChunkSaveClass &save) override {
        uint64_t token=reinterpret_cast<uintptr_t>(peer);
        return save.Write(&value,sizeof(value))==sizeof(value) && save.Write(&token,sizeof(token))==sizeof(token);
    }
    bool Load(ChunkLoadClass &load) override {
        uint64_t token=0;
        bool ok=load.Read(&value,sizeof(value))==sizeof(value) && load.Read(&token,sizeof(token))==sizeof(token);
        peer=reinterpret_cast<void*>(static_cast<uintptr_t>(token));
        REQUEST_POINTER_REMAP(&peer); SaveLoadSystemClass::Register_Post_Load_Callback(this);
        return ok;
    }
    void On_Post_Load() override { CHECK(peer); post_loaded=true; }
};
static SimplePersistFactoryClass<Record,0x000f1000> record_factory;
const PersistFactoryClass &Record::Get_Factory() const { return record_factory; }
class Records : public SaveLoadSubSystemClass {
public:
    Record first,second;
    std::array<std::unique_ptr<Record>,2> loaded;
    uint32 Chunk_ID() const override { return 0x000f2000; }
    const char *Name() const override { return "test records"; }
    bool Save(ChunkSaveClass &save) override {
        for (auto *r : {&first,&second}) { save.Begin_Chunk(r->Get_Factory().Chunk_ID()); r->Get_Factory().Save(save,r); save.End_Chunk(); }
        return true;
    }
    bool Load(ChunkLoadClass &load) override {
        int i=0;
        while(load.Open_Chunk()) { CHECK(i<2); auto *factory=SaveLoadSystemClass::Find_Persist_Factory(load.Cur_Chunk_ID()); CHECK(factory); loaded[i++].reset(static_cast<Record*>(factory->Load(load))); load.Close_Chunk(); }
        return i==2;
    }
};
static void save_roundtrip(const std::string &filename) {
    Records records; records.first.value=42; records.second.value=-9; records.first.peer=&records.second; records.second.peer=&records.first;
    RawFileClass file(filename.c_str()); CHECK(file.Open(FileClass::WRITE));
    { ChunkSaveClass save(&file); CHECK(SaveLoadSystemClass::Save(save,records)); }
    file.Close(); CHECK(file.Open(FileClass::READ));
    { ChunkLoadClass load(&file); CHECK(SaveLoadSystemClass::Load(load)); }
    file.Close();
    CHECK(records.loaded[0]->value==42 && records.loaded[1]->value==-9);
    CHECK(records.loaded[0]->peer==records.loaded[1].get() && records.loaded[1]->peer==records.loaded[0].get());
    CHECK(records.loaded[0]->post_loaded && records.loaded[1]->post_loaded);
}

// Legacy Win32 factories wrote four-byte address tokens. Keep those readable.
static void legacy_roundtrip(const std::string &filename) {
    Records records;
    RawFileClass file(filename.c_str()); CHECK(file.Open(FileClass::WRITE));
    {
        ChunkSaveClass save(&file); CHECK(save.Begin_Chunk(records.Chunk_ID()));
        for (uint32 token : {0x12345678u, 0x87654321u}) {
            CHECK(save.Begin_Chunk(record_factory.Chunk_ID()));
            CHECK(save.Begin_Chunk(0x00100100)); CHECK(save.Write(&token,4)==4); CHECK(save.End_Chunk());
            CHECK(save.Begin_Chunk(0x00100101));
            int32_t value=17; uint64_t peer=token==0x12345678u ? 0x87654321u : 0x12345678u;
            CHECK(save.Write(&value,4)==4 && save.Write(&peer,8)==8);
            CHECK(save.End_Chunk()); CHECK(save.End_Chunk());
        }
        CHECK(save.End_Chunk());
    }
    file.Close(); CHECK(file.Open(FileClass::READ));
    { ChunkLoadClass load(&file); CHECK(SaveLoadSystemClass::Load(load)); }
    file.Close(); CHECK(records.loaded[0]->peer==records.loaded[1].get());
    CHECK(records.loaded[1]->peer==records.loaded[0].get());
}

class TestDefinition : public DefinitionClass {
public:
    uint32 Get_Class_ID() const override { return 0x1000; }
    PersistClass *Create() const override { return new Record; }
    const PersistFactoryClass &Get_Factory() const override;
};
static SimplePersistFactoryClass<TestDefinition,0x000f3000> definition_factory;
const PersistFactoryClass &TestDefinition::Get_Factory() const { return definition_factory; }
static void definitions_parameters(const std::string &filename) {
    auto *def=new TestDefinition;
    def->Set_ID(101); def->Set_Name("Portable definition"); DefinitionMgrClass::Register_Definition(def);
    CHECK(DefinitionMgrClass::Find_Definition(101)==def);
    CHECK(DefinitionMgrClass::Find_Named_Definition("PORTABLE DEFINITION")==def);
    RawFileClass file(filename.c_str()); CHECK(file.Open(FileClass::WRITE));
    { ChunkSaveClass save(&file); CHECK(SaveLoadSystemClass::Save(save,_TheDefinitionMgr)); }
    file.Close(); DefinitionMgrClass::Free_Definitions(); CHECK(!DefinitionMgrClass::Find_Definition(101));
    CHECK(file.Open(FileClass::READ));
    { ChunkLoadClass load(&file); CHECK(SaveLoadSystemClass::Load(load)); }
    file.Close();
    def=static_cast<TestDefinition*>(DefinitionMgrClass::Find_Definition(101));
    CHECK(def && std::strcmp(def->Get_Name(),"Portable definition")==0);
    DefinitionMgrClass::Free_Definitions();
    int first=42,second=0;
    IntParameterClass input(&first,"input"),output(&second,"output");
    output.Copy_Value(input); CHECK(second==42 && output==input);
    input.Set_Value(-7); CHECK(first==-7 && input.Is_Modifed()); output.Copy_Value(input); CHECK(second==-7);
    std::unique_ptr<ParameterClass> constructed(ParameterClass::Construct(ParameterClass::TYPE_INT,&second,"constructed"));
    CHECK(constructed && constructed->Get_Type()==ParameterClass::TYPE_INT);
    CHECK(ParameterClass::Construct(ParameterClass::TYPE_SCRIPT,nullptr,"unsupported")==nullptr);
}
static void utilities(const std::string &filename) {
    CHECK(cMathUtil::Round(2.6)==3 && cMathUtil::Round(-2.6)==-3);
    CHECK(std::fabs(cMathUtil::Simple_Distance(0,0,3,4)-5)<0.0001);
    double x,y,angle; cMathUtil::Angle_To_Vector(90,x,y); CHECK(std::fabs(x-1)<0.0001 && std::fabs(y)<0.0001);
    cMathUtil::Vector_To_Angle(x,y,angle); CHECK(std::fabs(angle-90)<0.001);
    for(int i=0;i<100;++i) { int value=cMathUtil::Get_Uniform_Pdf_Int(3,8); CHECK(value>=3 && value<=8); }
    int h,m,s; cMiscUtil::Seconds_To_Hms(3661,h,m,s); CHECK(h==1 && m==1 && s==1);
    CHECK(cMiscUtil::Is_String_Same("Linux","LINUX") && cMiscUtil::Is_String_Different("Linux","Unix"));
    CHECK(cMiscUtil::Is_Alphanumeric('7') && cMiscUtil::Is_Alphabetic('A') && cMiscUtil::Is_Whitespace('\t'));
    char text[]="Linux \t"; cMiscUtil::Trim_Trailing_Whitespace(text); CHECK(std::strcmp(text,"Linux")==0);
    CHECK(std::strlen(cMiscUtil::Get_Text_Time())>0);
    RawFileClass file(filename.c_str()); CHECK(file.Open(FileClass::WRITE)); CHECK(file.Write("hello",5)==5); file.Close();
    CHECK(cMiscUtil::File_Exists(filename.c_str())); CHECK(!cMiscUtil::File_Is_Read_Only(filename.c_str()));
    StringClass id; cMiscUtil::Get_File_Id_String(filename.c_str(),id); CHECK(std::strstr(id," 5 0"));
    CHECK(::chmod(filename.c_str(),0444)==0); CHECK(cMiscUtil::File_Is_Read_Only(filename.c_str()));
    CHECK(::chmod(filename.c_str(),0644)==0); cMiscUtil::Remove_File(filename.c_str()); CHECK(!cMiscUtil::File_Exists(filename.c_str()));
}
int main() {
    TemporaryDirectory dir; WWMath::Init(); pointer_remapping(); save_roundtrip(dir.path+"/objects.bin");
    legacy_roundtrip(dir.path+"/legacy.bin"); definitions_parameters(dir.path+"/definitions.bin"); utilities(dir.path+"/utility.txt"); WWMath::Shutdown();
    std::puts("WWSaveLoad and Wwutil tests passed");
}
