// Single-cartridge ZIP import and local Genesis Plus GX BIOS discovery.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include "../engine/core/cd_hw/libchdr/deps/zlib-1.3.1/zlib.h"

namespace Media {
namespace detail {
namespace fs = std::filesystem;
using Data = std::vector<unsigned char>;
using Path = fs::path;
constexpr size_t romLimit = 32u*1024*1024;
constexpr size_t zipLimit = 64u*1024*1024;

template<class S> inline S lower(S s) {
    for (auto &c : s) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return s;
}
inline Data read(const Path &p, size_t limit) {
    std::ifstream in(p,std::ios::binary|std::ios::ate);
    if (!in) return {};
    auto n=in.tellg();
    if (n<=0 || uint64_t(n)>limit) return {};
    Data data(static_cast<size_t>(n));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()),data.size())) return {};
    return data;
}
inline bool plainFile(const Path &p) {
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && !(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
inline bool plainDir(const Path &p) {
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
// Never truncate an existing path, even if another process creates it concurrently.
inline bool writeNew(const Path &p,const Data &b) {
    HANDLE h=CreateFileW(p.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (h==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    bool ok=WriteFile(h,b.data(),DWORD(b.size()),&n,nullptr) && n==b.size() && FlushFileBuffers(h);
    if (!ok) {
        FILE_DISPOSITION_INFO discard{TRUE};
        SetFileInformationByHandle(h,FileDispositionInfo,&discard,sizeof(discard));
    }
    CloseHandle(h);
    return ok;
}
inline uint16_t u16(const Data &x,size_t p) {
    return uint16_t(x[p] | (uint16_t(x[p+1])<<8));
}
inline uint32_t u32(const Data &x,size_t p) {
    return uint32_t(u16(x,p)) | (uint32_t(u16(x,p+2))<<16);
}
inline bool inside(size_t off,size_t len,size_t end) {
    return off<=end && len<=end-off;
}
inline void check(bool yes,const wchar_t *message=L"ZIP 파일 구조가 잘못되었거나 파일이 손상되었습니다.") {
    if (!yes) throw message;
}
inline bool safeName(std::string s) {
    std::replace(s.begin(),s.end(),'\\','/');
    if (s.empty() || s.front()=='/' || s.find(':')!=s.npos || s.find('\0')!=s.npos) return false;
    for (size_t k=0;k<s.size();) {
        size_t end=s.find('/',k);
        if (end==s.npos) end=s.size();
        std::string part=s.substr(k,end-k);
        while (!part.empty() && part.back()==' ') part.pop_back();
        if (part=="..") return false;
        k=end+1;
    }
    return true;
}
struct Entry {
    uint32_t pos=0,size=0,packed=0,crc=0;
    uint16_t method=0,flags=0;
    std::string name,ext;
};
inline Entry choose(const Data &x) {
    check(x.size()>=22);
    size_t p=x.size()-22, low=(p>65535?p-65535:0);
    while (u32(x,p)!=0x06054b50 || p+22+u16(x,p+20)!=x.size()) {
        check(p>low);
        --p;
    }
    const size_t count=u16(x,p+10),start=u32(x,p+16),sz=u32(x,p+12);
    check(!u16(x,p+4) && !u16(x,p+6) && u16(x,p+8)==count && count<=4096 &&
          start!=0xffffffffu && sz!=0xffffffffu,
          L"분할 ZIP, ZIP64 또는 항목이 너무 많은 압축 파일은 지원하지 않습니다.");
    check(inside(start,sz,p));
    const size_t end=start+sz;
    p=start;
    Entry chosen;
    for(size_t i=0;i<count;i++) {
        check(inside(p,46,end) && u32(x,p)==0x02014b50);
        size_t n=u16(x,p+28),extra=u16(x,p+30),comment=u16(x,p+32);
        check(n>0 && inside(p+46,n+extra+comment,end) && u16(x,p+34)==0);
        std::string name(reinterpret_cast<const char*>(&x[p+46]),n);
        check(safeName(name) && ((u32(x,p+38)>>16)&0170000)!=0120000,
              L"압축 파일에 안전하지 않은 경로나 심볼릭 링크가 있어 중단했습니다.");
        std::string leaf=lower(name.substr(name.find_last_of("/\\")+1));
        const auto dot=leaf.rfind('.');
        const auto ext=(dot==leaf.npos?std::string():leaf.substr(dot));
        bool skip=leaf.empty() || leaf[0]=='.' || name.rfind("__MACOSX/",0)==0 ||
                  leaf=="readme.md" || leaf=="license.md" || leaf=="changelog.md";
        if (!skip) {
            check(ext!=".cue" && ext!=".iso" && ext!=".chd" && ext!=".m3u",
                  L"CD 게임은 압축을 푼 뒤 CUE, CHD, ISO 또는 M3U 파일을 직접 선택하세요.");
            if (ext==".md" || ext==".gen" || ext==".smd" || ext==".mdx" || ext==".bin" ||
                ext==".68k" || ext==".sgd" || ext==".sms" || ext==".gg" || ext==".sg" || ext==".bms") {
                check(chosen.name.empty(), L"롬이 여러 개 있습니다. 압축을 풀고 실행할 롬 하나를 선택하세요.");
                chosen={u32(x,p+42),u32(x,p+24),u32(x,p+20),u32(x,p+16),
                        u16(x,p+10),u16(x,p+8),name,ext};
            }
        }
        p+=46+n+extra+comment;
    }
    check(p==end);
    check(!chosen.name.empty(),L"ZIP 안에 지원하는 카트리지 롬이 없습니다.");
    check(!(chosen.flags&0x2041),L"암호가 걸린 ZIP 파일은 지원하지 않습니다.");
    check(chosen.method==0 || chosen.method==8,L"ZIP의 저장 또는 Deflate 압축 방식만 지원합니다.");
    check(chosen.size && chosen.size<=romLimit,L"롬이 비어 있거나 32MiB를 넘습니다.");
    // Match the local header without trusting its potentially deferred sizes.
    p=chosen.pos;
    check(inside(p,30,start) && u32(x,p)==0x04034b50);
    const size_t n=u16(x,p+26),extra=u16(x,p+28);
    check(chosen.flags==u16(x,p+6) && chosen.method==u16(x,p+8));
    check(inside(p+30,n+extra,start) && n==chosen.name.size() &&
          std::memcmp(&x[p+30],chosen.name.data(),n)==0);
    if (!(chosen.flags&8))
        check(u32(x,p+14)==chosen.crc && u32(x,p+18)==chosen.packed && u32(x,p+22)==chosen.size);
    p+=30+n+extra;
    check(chosen.packed && inside(p,chosen.packed,start));
    chosen.pos=uint32_t(p);
    return chosen;
}
inline Data unpack(const Data &x,const Entry &e) {
    Data y(e.size);
    if (!e.method) {
        check(e.size==e.packed);
        std::memcpy(y.data(),x.data()+e.pos,e.size);
    } else {
        z_stream z{};
        z.next_in=const_cast<Bytef*>(x.data()+e.pos);
        z.avail_in=e.packed;
        z.next_out=y.data();
        z.avail_out=e.size;
        check(inflateInit2(&z,-MAX_WBITS)==Z_OK,L"ZIP 압축 해제를 시작할 수 없습니다.");
        int rc=inflate(&z,Z_FINISH);
        inflateEnd(&z);
        check(rc==Z_STREAM_END && z.total_in==e.packed && z.total_out==e.size,
              L"ZIP의 롬 데이터를 끝까지 풀 수 없습니다.");
    }
    check(crc32(0,y.data(),e.size)==e.crc,L"압축을 푼 롬의 CRC32가 일치하지 않습니다.");
    return y;
}
inline wchar_t regionName(std::wstring name) {
    for(auto &c:name) if (!(c>=L'a' && c<=L'z') && !(c>=L'0' && c<=L'9')) c=L' ';
    name=L" "+name+L" ";
    auto has=[&](const wchar_t *v){return name.find(v)!=name.npos;};
    if (has(L" jp ")||has(L" japan ")||has(L" j ")||has(L" jpn ")||has(L" ntscj ")) return L'J';
    if (has(L" us ")||has(L" usa ")||has(L" u ")||has(L" ntscu ")) return L'U';
    if (has(L" eu ")||has(L" europe ")||has(L" e ")||has(L" eur ")||has(L" pal ")) return L'E';
    return 0;
}
inline std::wstring biosTarget(const Path &p,Data &b) {
    std::wstring name=lower(p.filename().wstring());
    if (b.size()==0x20200 || b.size()==0xa00) b.erase(b.begin(),b.begin()+512);
    if (b.size()<1024 || std::all_of(b.begin()+1,b.end(),[&](unsigned char c){return c==b.front();})) return {};
    auto named=[&](const wchar_t *part){return name.find(part)!=name.npos;};
    auto has=[&](size_t offset,const char *part){return std::memcmp(b.data()+offset,part,std::strlen(part))==0;};
    if ((b.size()==0x20000 || b.size()==0x800) && has(0x100,"ESAG"))
        for(size_t k=0;k<b.size();k+=2) std::swap(b[k],b[k+1]);
    if (b.size()==0x20000 && has(0x100,"SEGA")) {
        std::string title(reinterpret_cast<const char*>(b.data()+0x120),96);
        if (title.find("BOOT")==title.npos && !has(0x180,"BR ")) return {};
        wchar_t region=0;
        for(size_t j=0x1f0;j<0x200;j++) {
            if (b[j]=='J' || b[j]=='U' || b[j]=='E') {
                if (region && region!=b[j]) { region=0;break; }
                region=b[j];
            }
        }
        if (!region) region=regionName(name);
        if (region) return std::wstring(L"bios_CD_")+region+L".bin";
    }
    if (b.size()==0x800 && has(0x100,"SEGA") &&
        (has(0x180,"OS ") || named(L"tmss") || named(L"bios") || named(L"genesis")))
        return L"bios_MD.bin";
    if (b.size()==1024 && (named(L"majesco") || named(L"game gear") || named(L"gamegear") ||
        (named(L"bios") && named(L"gg"))) && !named(L"32x")) return L"bios.gg";
    if ((named(L"sms") || named(L"master system") || named(L"mastersystem") || named(L"mark iii")) &&
        (named(L"bios") || named(L"boot")) && b.size()>=8192 && !(b.size()&(b.size()-1))) {
        wchar_t region=regionName(name);
        if (region) return std::wstring(L"bios_")+region+L".sms";
    }
    return {};
}
} // namespace detail

inline std::wstring prepare(const std::wstring &file,const std::wstring &cache,std::wstring &error) {
    using namespace detail;
    error.clear();
    try {
        check(!file.empty(),L"게임 파일을 선택하세요.");
        const Path src=fs::absolute(Path(file)).lexically_normal();
        if (lower(src.extension().wstring())!=L".zip") return src.wstring();
        const Data archive=read(src,zipLimit);
        check(!archive.empty(),L"ZIP을 읽을 수 없습니다. 파일 크기는 64MiB 이하여야 합니다.");
        const Entry entry=choose(archive);
        const Data bytes=unpack(archive,entry);
        check(!cache.empty(),L"압축 해제 폴더가 지정되지 않았습니다.");
        const Path dir=fs::absolute(Path(cache)).lexically_normal();
        std::error_code ec;
        fs::create_directories(dir,ec);
        check(!ec && plainDir(dir),L"압축 해제 폴더를 사용할 수 없습니다.");
        // The archive name never becomes a Windows path. Only a validated
        // ASCII suffix and content identifiers appear in the cache name.
        wchar_t id[48];
        std::swprintf(id,48,L"gx-%08x-%08x",unsigned(entry.crc),unsigned(entry.size));
        Path dst=dir/(std::wstring(id)+std::wstring(entry.ext.begin(),entry.ext.end()));
        if (!writeNew(dst,bytes))
            check(plainFile(dst) && read(dst,romLimit)==bytes,
                  L"캐시 파일을 저장할 수 없거나 이전 파일과 충돌합니다. 캐시 폴더를 확인하세요.");
        return dst.wstring();
    } catch (const wchar_t *why) { error=why; }
      catch (...) { error=L"게임 파일 경로나 압축 내용을 확인하세요."; }
    return {};
}

inline void discover(const std::wstring &biosDir) {
    using namespace detail;
    if (biosDir.empty()) return;
    try {
        const Path dir=fs::absolute(Path(biosDir)).lexically_normal();
        if (!plainDir(dir)) return;
        // No search outside the specified folder, no symlinks and no overwrite.
        std::vector<Path> files;
        for (const auto &e:fs::directory_iterator(dir)) if (plainFile(e.path())) files.push_back(e.path());
        std::sort(files.begin(),files.end());
        for (const auto &p:files) {
            auto ext=lower(p.extension().wstring());
            if (!(ext==L".bin" || ext==L".rom" || ext==L".bios" || ext==L".md" || ext==L".gen" ||
                  ext==L".gg" || ext==L".sms" || ext.empty())) continue;
            Data b=read(p,0x20200);
            auto target=biosTarget(p,b);
            if (!target.empty() && GetFileAttributesW((dir/target).c_str())==INVALID_FILE_ATTRIBUTES)
                writeNew(dir/target,b);
        }
    } catch (...) { /* Optional BIOS discovery must not prevent cartridge startup. */ }
}
} // namespace Media

