#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>
#include <memory>
#include <cstdint>
namespace lp {
using Str = std::wstring;
struct Handle {
    HANDLE h=INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE v=INVALID_HANDLE_VALUE):h(v){}
    ~Handle(){if(*this) CloseHandle(h);}
    Handle(const Handle&)=delete;
    Handle(Handle&& a) noexcept:h(a.h){a.h=INVALID_HANDLE_VALUE;}
    explicit operator bool()const{return h!=INVALID_HANDLE_VALUE && h!=nullptr;}
};
bool validName(const Str&);
bool local(const Str&,bool dir=false);
uint64_t modifiedTime(HANDLE file);
bool unchanged(const Str& path,uint64_t modified);
Handle readFile(const Str&);
Str parent(const Str&);
Str join(const Str&,const Str&);
Str name(const Str&);
Str ext(const Str&);
Str imagePattern();
std::vector<Str> imageExtensions();
bool supported(const Str&);
}
