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
#include "registry.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#ifndef _WIN32
#include "utf8.h"
#endif
#include <locale>
#include <unistd.h>

namespace {
using Values = std::map<std::string,std::string>;
using Store = std::map<std::string,Values>;
std::recursive_mutex &Store_Mutex() { static std::recursive_mutex mutex; return mutex; }
std::string Canonical(const char *text) {
    std::string result=text ? text : "";
    for (char &c:result) { if (c=='\\') c='/'; c=static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
    return result;
}
std::string Registry_Path() {
    if (const char *p=std::getenv("CNC_REGISTRY_PATH"); p && *p) return p;
    if (const char *p=std::getenv("XDG_CONFIG_HOME"); p && *p) return std::string(p)+"/CnCGenerals/registry.ini";
    if (const char *p=std::getenv("HOME"); p && *p) return std::string(p)+"/.config/CnCGenerals/registry.ini";
    return "./CnCGenerals/registry.ini";
}
std::string Encode(const std::string &text) {
    std::string result;
    static const char digits[]="0123456789abcdef";
    for (unsigned char c:text) {
        if (std::isalnum(c) || c=='/' || c=='_' || c=='-' || c=='.') result+=c;
        else { result+='%'; result+=digits[c>>4]; result+=digits[c&15]; }
    }
    return result;
}
int Digit(char c) { return c>='0'&&c<='9' ? c-'0' : c>='a'&&c<='f' ? c-'a'+10 : c>='A'&&c<='F' ? c-'A'+10 : -1; }
std::string Decode(const std::string &text) {
    std::string result;
    for (size_t i=0;i<text.size();++i) {
        if (text[i]=='%' && i+2<text.size() && Digit(text[i+1])>=0 && Digit(text[i+2])>=0) {
            result+=static_cast<char>((Digit(text[i+1])<<4)|Digit(text[i+2])); i+=2;
        } else result+=text[i];
    }
    return result;
}
Store Read_Store(const std::string &path) {
    std::ifstream input(path);
    Store store;
    std::string line,section;
    bool in_section=false;
    while (std::getline(input,line)) {
        if (!line.empty() && line.back()=='\r') line.pop_back();
        if (line.empty() || line[0]=='#' || line[0]==';') continue;
        if (line.front()=='[' && line.back()==']') {
            section=Canonical(Decode(line.substr(1,line.size()-2)).c_str()); store[section]; in_section=true;
        } else if (in_section) {
            auto equals=line.find('=');
            if (equals!=std::string::npos) store[section][Canonical(Decode(line.substr(0,equals)).c_str())]=Decode(line.substr(equals+1));
        }
    }
    return store;
}
bool Write_Store(const std::string &path, const Store &store) {
    namespace fs=std::filesystem;
    std::error_code ec;
    if (!fs::path(path).parent_path().empty()) fs::create_directories(fs::path(path).parent_path(),ec);
    if (ec) return false;
    std::string temporary=path+".tmp.XXXXXX";
    int fd=mkstemp(temporary.data());
    if (fd<0) return false;
    close(fd);
    std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
    output<<"; CnC Generals Zero Hour registry. Percent escapes preserve special characters.\n";
    for (const auto &section:store) {
        output<<'['<<Encode(section.first)<<"]\n";
        for (const auto &value:section.second) output<<Encode(value.first)<<'='<<Encode(value.second)<<'\n';
        output<<'\n';
    }
    output.close();
    if (!output) { fs::remove(temporary,ec); return false; }
    fs::rename(temporary,path,ec);
    if (ec) { fs::remove(temporary,ec); return false; }
    return true;
}
std::string Get(const std::string &path,const std::string &section,const char *name,const std::string &fallback={}) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex());
    auto store=Read_Store(path); auto s=store.find(section);
    if (s==store.end()) return fallback;
    auto value=s->second.find(Canonical(name)); return value==s->second.end() ? fallback : value->second;
}
void Set(const std::string &path,const std::string &section,const char *name,const std::string &value) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex());
    auto store=Read_Store(path); store[section][Canonical(name)]=value; Write_Store(path,store);
}
bool In_Tree(const std::string &key,const std::string &root) {
    return root.empty() || key==root || (key.size()>root.size() && key.compare(0,root.size(),root)==0 && key[root.size()]=='/');
}
std::string UTF8(const WCHAR *text) { return text ? WWLibUTF8::From_Wide(text) : ""; }
}

bool RegistryClass::IsLocked=false;
bool RegistryClass::Exists(const char *key) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); return Read_Store(Registry_Path()).count(Canonical(key))!=0;
}
RegistryClass::RegistryClass(const char *key,bool create) : KeyPath(Canonical(key)), StorePath(Registry_Path()), IsValid(false) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex());
    auto store=Read_Store(StorePath); IsValid=store.count(KeyPath)!=0;
    if (!IsValid && create && !IsLocked) { store[KeyPath]; IsValid=Write_Store(StorePath,store); }
}
RegistryClass::~RegistryClass()=default;
int RegistryClass::Get_Int(const char *name,int fallback) {
    auto text=Get(StorePath,KeyPath,name); char *end=nullptr;
    errno=0; long number=std::strtol(text.c_str(),&end,10);
    return text.empty() || *end || errno || number<INT32_MIN || number>INT32_MAX ? fallback : static_cast<int>(number);
}
void RegistryClass::Set_Int(const char *name,int value) { if (IsValid&&!IsLocked) Set(StorePath,KeyPath,name,std::to_string(value)); }
bool RegistryClass::Get_Bool(const char *name,bool fallback) { return Get_Int(name,fallback ? 1:0)!=0; }
void RegistryClass::Set_Bool(const char *name,bool value) { Set_Int(name,value ? 1:0); }
float RegistryClass::Get_Float(const char *name,float fallback) {
    auto text=Get(StorePath,KeyPath,name); std::istringstream input(text); input.imbue(std::locale::classic());
    float result; if (!(input>>result)) return fallback; input>>std::ws; return input.eof() ? result : fallback;
}
void RegistryClass::Set_Float(const char *name,float value) {
    std::ostringstream text; text.imbue(std::locale::classic()); text<<std::setprecision(std::numeric_limits<float>::max_digits10)<<value;
    if (IsValid&&!IsLocked) Set(StorePath,KeyPath,name,text.str());
}
char *RegistryClass::Get_String(const char *name,char *value,int size,const char *fallback) {
    auto text=Get(StorePath,KeyPath,name,fallback ? fallback:"");
    if (value && size>0) { auto n=std::min(text.size(),static_cast<size_t>(size-1)); std::memcpy(value,text.data(),n); value[n]=0; }
    return value;
}
void RegistryClass::Get_String(const char *name,StringClass &value,const char *fallback) { value=Get(StorePath,KeyPath,name,fallback ? fallback:"").c_str(); }
void RegistryClass::Set_String(const char *name,const char *value) { if (IsValid&&!IsLocked) Set(StorePath,KeyPath,name,value ? value:""); }
void RegistryClass::Get_String(const WCHAR *name,WideStringClass &value,const WCHAR *fallback) {
    auto text=Get(StorePath,KeyPath,UTF8(name).c_str(),UTF8(fallback));
    value=WWLibUTF8::To_Wide(text.c_str()).c_str();
}
void RegistryClass::Set_String(const WCHAR *name,const WCHAR *value) { Set_String(UTF8(name).c_str(),UTF8(value).c_str()); }
void RegistryClass::Set_Bin(const char *name,const void *buffer,int size) {
    if (size<0 || (size && !buffer)) return;
    std::string text="hex:"; static const char digits[]="0123456789abcdef";
    const auto *bytes=static_cast<const unsigned char *>(buffer);
    for (int i=0;i<size;++i) { text+=digits[bytes[i]>>4]; text+=digits[bytes[i]&15]; }
    if (IsValid&&!IsLocked) Set(StorePath,KeyPath,name,text);
}
int RegistryClass::Get_Bin_Size(const char *name) { auto text=Get(StorePath,KeyPath,name); return text.rfind("hex:",0)==0 ? static_cast<int>((text.size()-4)/2):0; }
void RegistryClass::Get_Bin(const char *name,void *buffer,int size) {
    if (!buffer || size<=0) return;
    auto text=Get(StorePath,KeyPath,name); if (text.rfind("hex:",0)!=0) return;
    auto *bytes=static_cast<unsigned char *>(buffer);
    for (int i=0;i<size && 5+2*static_cast<size_t>(i)<text.size();++i) {
        int a=Digit(text[4+i*2]),b=Digit(text[5+i*2]); if (a<0||b<0) break; bytes[i]=static_cast<unsigned char>((a<<4)|b);
    }
}
void RegistryClass::Get_Value_List(DynamicVectorClass<StringClass> &list) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); list.Delete_All();
    auto store=Read_Store(StorePath); for (const auto &value:store[KeyPath]) list.Add(StringClass(value.first.c_str()));
}
void RegistryClass::Delete_Value(const char *name) {
    if (!IsValid||IsLocked) return;
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); auto store=Read_Store(StorePath); store[KeyPath].erase(Canonical(name)); Write_Store(StorePath,store);
}
void RegistryClass::Deleta_All_Values() {
    if (!IsValid||IsLocked) return;
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); auto store=Read_Store(StorePath); store[KeyPath].clear(); Write_Store(StorePath,store);
}
void RegistryClass::Delete_Registry_Tree(char *path) {
    if (IsLocked) return;
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); auto store=Read_Store(Registry_Path()); auto root=Canonical(path);
    for (auto it=store.begin();it!=store.end();) if (In_Tree(it->first,root)) it=store.erase(it); else ++it;
    Write_Store(Registry_Path(),store);
}
void RegistryClass::Save_Registry(const char *filename,char *path) {
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); auto store=Read_Store(Registry_Path()); Store filtered; auto root=Canonical(path);
    for (const auto &section:store) if (In_Tree(section.first,root)) filtered.insert(section);
    Write_Store(filename,filtered);
}
void RegistryClass::Load_Registry(const char *filename,char *old_path,char *new_path) {
    if (IsLocked) return;
    std::lock_guard<std::recursive_mutex> lock(Store_Mutex()); auto store=Read_Store(Registry_Path()); auto root=Canonical(old_path),target=Canonical(new_path);
    for (const auto &section:Read_Store(filename)) if (In_Tree(section.first,root)) {
        std::string key=target+section.first.substr(root.size());
        for (const auto &value:section.second) store[key][value.first]=value.second;
        store[key];
    }
    Write_Store(Registry_Path(),store);
}

#else


/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Westwood Library                                             *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwlib/registry.cpp                           $*
 *                                                                                             *
 *                      $Author:: Patrick                                                     $*
 *                                                                                             *
 *                     $Modtime:: 8/16/01 11:40a                                              $*
 *                                                                                             *
 *                    $Revision:: 10                                                          $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "registry.h"
#include <assert.h>
#include <windows.h>

//#include "wwdebug.h"

/*
**
*/
RegistryClass::RegistryClass( const char * sub_key ) :
	IsValid( false )
{
	DWORD disposition;
	HKEY	key;
	assert( sizeof(HKEY) == sizeof(int) );
	if (::RegCreateKeyEx( HKEY_LOCAL_MACHINE, sub_key,
			0, NULL, 0, KEY_ALL_ACCESS, NULL,
			&key, &disposition ) == ERROR_SUCCESS) {
		IsValid = true;
		Key = (int)key;
	}
}

RegistryClass::~RegistryClass( void )
{
	if ( IsValid ) {
		if (::RegCloseKey( (HKEY)Key ) != ERROR_SUCCESS) {		// Close the reg key
		}
		IsValid = false;
	}
}

int	RegistryClass::Get_Int( const char * name, int def_value )
{
	assert( IsValid );
	DWORD type, data = 0, data_len = sizeof( data );
	if (( ::RegQueryValueEx( (HKEY)Key, name, NULL, &type, (LPBYTE)&data, &data_len ) == 
		ERROR_SUCCESS ) && ( type == REG_DWORD )) {
	} else {
		data = def_value;
	}
	return data;
}

void	RegistryClass::Set_Int( const char * name, int value )
{
	assert( IsValid );
	if (::RegSetValueEx( (HKEY)Key, name, 0, REG_DWORD, (LPBYTE)&value, sizeof( DWORD ) ) != 
			ERROR_SUCCESS) {
	}
}


bool	RegistryClass::Get_Bool( const char * name, bool def_value )
{
	return (Get_Int( name, def_value ) != 0);
}

void	RegistryClass::Set_Bool( const char * name, bool value )
{
	Set_Int( name, value ? 1 : 0 );
}


float	RegistryClass::Get_Float( const char * name, float def_value )
{
	assert( IsValid );
	float data = 0;
	DWORD type, data_len = sizeof( data );
	if (( ::RegQueryValueEx( (HKEY)Key, name, NULL, &type, (LPBYTE)&data, &data_len ) == 
		ERROR_SUCCESS ) && ( type == REG_DWORD )) {
	} else {
		data = def_value;
	}
	return data;
}

void	RegistryClass::Set_Float( const char * name, float value )
{
	assert( IsValid );
	if (::RegSetValueEx( (HKEY)Key, name, 0, REG_DWORD, (LPBYTE)&value, sizeof( DWORD ) ) != 
			ERROR_SUCCESS) {
	}
}

int RegistryClass::Get_Bin_Size( const char * name )
{
	assert( IsValid );

	unsigned long size = 0;
	::RegQueryValueEx( (HKEY)Key, name, NULL, NULL, NULL, &size );	
	return size;
}


void RegistryClass::Get_Bin( const char * name, void *buffer, int buffer_size )
{
	assert( IsValid );
	assert( buffer != NULL );
	assert( buffer_size > 0 );

	unsigned long size = buffer_size;
	::RegQueryValueEx( (HKEY)Key, name, NULL, NULL, (LPBYTE)buffer, &size );	
	return ;
}

void	RegistryClass::Set_Bin( const char * name, const void *buffer, int buffer_size )
{
	assert( IsValid );
	assert( buffer != NULL );
	assert( buffer_size > 0 );

	::RegSetValueEx( (HKEY)Key, name, 0, REG_BINARY, (LPBYTE)buffer, buffer_size );	
	return ;
}

void	RegistryClass::Get_String( const char * name, StringClass &string, const char *default_string )
{
	assert( IsValid );
	string = (default_string == NULL) ? "" : default_string;

	//
	//	Get the size of the entry
	//
	DWORD data_size = 0;
	DWORD type = 0;
	LONG result = ::RegQueryValueEx ((HKEY)Key, name, NULL, &type, NULL, &data_size);
	if (result == ERROR_SUCCESS && type == REG_SZ) {

		//
		//	Read the entry from the registry
		//
		::RegQueryValueEx ((HKEY)Key, name, NULL, &type,
			(LPBYTE)string.Get_Buffer (data_size), &data_size);
	}
			
	return ;
}


char *RegistryClass::Get_String( const char * name, char *value, int value_size,
   const char * default_string )
{
	assert( IsValid );
	DWORD type = 0;
	if (( ::RegQueryValueEx( (HKEY)Key, name, NULL, &type, (LPBYTE)value, (DWORD*)&value_size ) == 
			ERROR_SUCCESS ) && ( type == REG_SZ )) {
	} else {
		//*value = 0;
		//value = (char *) default_string;
      if (default_string == NULL) {
		   *value = 0;
      } else {
         assert(strlen(default_string) < (unsigned int) value_size);
         strcpy(value, default_string);
      }
	}
	return value;
}

void	RegistryClass::Set_String( const char * name, const char *value )
{
	assert( IsValid );
   int size = strlen( value ) + 1; // must include NULL
	if (::RegSetValueEx( (HKEY)Key, name, 0, REG_SZ, (LPBYTE)value, size ) != 
		ERROR_SUCCESS ) {
	}
}

void	RegistryClass::Get_Value_List( DynamicVectorClass<StringClass> &list )
{
	char value_name[128];

	//
	//	Simply enumerate all the values in this key
	//
	int index = 0;
	unsigned long sizeof_name = sizeof (value_name);
	while (::RegEnumValue ((HKEY)Key, index ++,
					value_name, &sizeof_name, 0, NULL, NULL, NULL) == ERROR_SUCCESS)
	{
		sizeof_name = sizeof (value_name);

		//
		//	Add this value name to the list
		//
		list.Add( value_name );
	}

	return ;
}

void	RegistryClass::Delete_Value( const char * name)
{
	::RegDeleteValue( (HKEY)Key, name );
	return ;
}

void	RegistryClass::Deleta_All_Values( void )
{
	//
	//	Build a list of the values in this key
	//
	DynamicVectorClass<StringClass> value_list;
	Get_Value_List (value_list);

	//
	//	Loop over and delete each value
	//
	for (int index = 0; index < value_list.Count (); index ++) {
		Delete_Value( value_list[index] );
	}

	return ;
}


void	RegistryClass::Get_String( const WCHAR * name, WideStringClass &string, const WCHAR *default_string )
{
	assert( IsValid );
	string = (default_string == NULL) ? L"" : default_string;

	//
	//	Get the size of the entry
	//
	DWORD data_size = 0;
	DWORD type = 0;
	LONG result = ::RegQueryValueExW ((HKEY)Key, name, NULL, &type, NULL, &data_size);
	if (result == ERROR_SUCCESS && type == REG_SZ) {

		//
		//	Read the entry from the registry
		//
		::RegQueryValueExW ((HKEY)Key, name, NULL, &type,
			(LPBYTE)string.Get_Buffer ((data_size / 2) + 1), &data_size);
	}
			
	return ;
}


void	RegistryClass::Set_String( const WCHAR * name, const WCHAR *value )
{
	assert( IsValid );

   //
	//	Determine the size
	//
	int size = wcslen( value ) + 1;
	size		= size * 2;
	
	//
	//	Set the registry key
	//
	::RegSetValueExW ( (HKEY)Key, name, 0, REG_SZ, (LPBYTE)value, size );
	return ;
}

#endif // _WIN32
