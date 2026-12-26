// Win32 Unicode wire representation; native WideChar remains wchar_t.
#pragma once
#include <cstdint>
#include <vector>
#include <string>
namespace UnicodeWire {
inline std::vector<uint8_t> encode(const wchar_t *text) {
    std::vector<uint8_t> bytes;
    auto unit=[&](uint16_t u) { bytes.push_back(uint8_t(u)); bytes.push_back(uint8_t(u>>8)); };
    for (;*text;++text) {
        uint32_t c=static_cast<uint32_t>(*text);
        if (c>0x10ffff) c=0xfffd;
        if (c<=0xffff) unit(static_cast<uint16_t>(c));
        else { c-=0x10000; unit(uint16_t(0xd800+(c>>10))); unit(uint16_t(0xdc00+(c&1023))); }
    }
    return bytes;
}
inline std::wstring decode(const uint8_t *bytes,size_t size) {
    std::wstring text;
    for (size_t i=0;i+1<size;i+=2) {
        uint32_t u=uint32_t(bytes[i])|(uint32_t(bytes[i+1])<<8);
        if (sizeof(wchar_t)>2 && u>=0xd800 && u<=0xdbff && i+3<size) {
            uint32_t v=uint32_t(bytes[i+2])|(uint32_t(bytes[i+3])<<8);
            if(v>=0xdc00 && v<=0xdfff) { u=0x10000+((u-0xd800)<<10)+(v-0xdc00); i+=2; }
        }
        text.push_back(static_cast<wchar_t>(u));
    }
    return text;
}
}
