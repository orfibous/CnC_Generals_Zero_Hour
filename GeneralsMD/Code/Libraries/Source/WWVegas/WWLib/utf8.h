// Linux native WWLib string conversion. SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>

namespace WWLibUTF8 {
inline std::string From_Wide(const wchar_t *text) {
    std::string result;
    if (!text) return result;
    while (*text) {
        uint32_t c=static_cast<uint32_t>(*text++);
        if (c>0x10ffff || (c>=0xd800 && c<=0xdfff)) throw std::range_error("Invalid Unicode scalar");
        if (c<0x80) result+=static_cast<char>(c);
        else if (c<0x800) {
            result+=static_cast<char>(0xc0|(c>>6)); result+=static_cast<char>(0x80|(c&63));
        } else if (c<0x10000) {
            result+=static_cast<char>(0xe0|(c>>12)); result+=static_cast<char>(0x80|((c>>6)&63)); result+=static_cast<char>(0x80|(c&63));
        } else {
            result+=static_cast<char>(0xf0|(c>>18)); result+=static_cast<char>(0x80|((c>>12)&63));
            result+=static_cast<char>(0x80|((c>>6)&63)); result+=static_cast<char>(0x80|(c&63));
        }
    }
    return result;
}
inline std::wstring To_Wide(const char *text) {
    std::wstring result;
    if (!text) return result;
    auto *p=reinterpret_cast<const unsigned char *>(text);
    while (*p) {
        uint32_t c=*p++, minimum=0;
        int remaining=0;
        if (c>=0xf0 && c<=0xf4) { c&=7; remaining=3; minimum=0x10000; }
        else if (c>=0xe0 && c<=0xef) { c&=15; remaining=2; minimum=0x800; }
        else if (c>=0xc2 && c<=0xdf) { c&=31; remaining=1; minimum=0x80; }
        else if (c>=0x80) throw std::range_error("Invalid UTF-8 lead byte");
        for (int i=0;i<remaining;++i) {
            if ((*p&0xc0)!=0x80) throw std::range_error("Invalid UTF-8 continuation");
            c=(c<<6)|(*p++&63);
        }
        if (c<minimum || c>0x10ffff || (c>=0xd800 && c<=0xdfff)) throw std::range_error("Invalid UTF-8 scalar");
        result+=static_cast<wchar_t>(c);
    }
    return result;
}
} // namespace WWLibUTF8
