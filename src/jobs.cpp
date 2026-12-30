#include <windows.h>
#include <objbase.h>
#include <shlwapi.h>
#include "jobs.h"
namespace lp {
std::vector<Entry> list(const Str& folder,int sort,const std::atomic_uint& epoch,unsigned id){
    std::vector<Entry> r;
    if(!local(folder,true))return r;
    WIN32_FIND_DATAW d{};
    HANDLE h=FindFirstFileExW(join(folder,L"*").c_str(),FindExInfoBasic,&d,FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH);
    if(h==INVALID_HANDLE_VALUE)return r;
    do{
        if(id!=epoch)break;
        if((d.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|0x440000))||!supported(d.cFileName)||!validName(d.cFileName))continue;
        Entry e{join(folder,d.cFileName)};
        e.date=(uint64_t(d.ftLastWriteTime.dwHighDateTime)<<32)|d.ftLastWriteTime.dwLowDateTime;
        e.size=(uint64_t(d.nFileSizeHigh)<<32)|d.nFileSizeLow;
        if(sort==3){auto im=decode(e.path,0,0,true);if(im)e.area=uint64_t(im->sourceW)*im->sourceH;}
        r.push_back(std::move(e));
    }while(FindNextFileW(h,&d));
    FindClose(h);
    std::sort(r.begin(),r.end(),[sort](auto& a,auto& b){
        if(sort==1&&a.date!=b.date)return a.date>b.date;
        if(sort==2&&a.size!=b.size)return a.size>b.size;
        if(sort==3&&a.area!=b.area)return a.area>b.area;
        return StrCmpLogicalW(a.path.c_str(),b.path.c_str())<0;
    });
    return r;
}
}
