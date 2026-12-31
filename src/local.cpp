#include "local.h"
#include <cwctype>
namespace lp {
Str parent(const Str& s){auto i=s.find_last_of(L'\\');return s.substr(0,i==2?3:i);}
Str name(const Str& s){return s.substr(s.find_last_of(L'\\')+1);}
Str join(const Str& d,const Str& n){return d+(d.ends_with(L"\\")?L"":L"\\")+n;}
Str ext(const Str& s){
    auto n=name(s); auto i=n.rfind(L'.'); if(i==Str::npos)return {};
    n.erase(0,i+1); for(auto& c:n)c=(wchar_t)towlower(c);return n;
}
static const Str types=L"|jpg|jpeg|jfif|jpe|png|bmp|dib|rle|ico|wdp|jxr|hdp|tif|tiff|gif|webp|tga|qoi|svg|heic|heif|avif|3fr|ari|arw|bay|cap|cr2|cr3|crw|dcs|dcr|drf|eip|erf|fff|iiq|k25|kdc|mef|mos|mrw|nef|nrw|orf|ori|pef|ptx|pxn|raf|raw|rw2|rwl|sr2|srf|srw|x3f|dng|";
std::vector<Str> imageExtensions(){
    std::vector<Str> list;
    for(size_t start=1;start<types.size();){
        auto end=types.find(L'|',start);
        list.push_back(types.substr(start,end-start));
        start=end+1;
    }
    return list;
}
Str imagePattern(){
    Str pattern;
    for(const auto& e:imageExtensions()){
        if(!pattern.empty())pattern+=L';';
        pattern+=L"*."+e;
    }
    return pattern;
}
bool supported(const Str& s){
    return types.find(L"|"+ext(s)+L"|")!=Str::npos;
}
bool validName(const Str& n){
    if(n.empty()||n.size()>255||n.back()==L'.'||n.back()==L' '||n.find_first_of(L":/\\*?\"<>|")!=Str::npos)return false;
    for(auto c:n)if(c<32)return false;
    auto a=n.substr(0,n.find(L'.'));
    while(!a.empty()&&a.back()==L' ')a.pop_back();
    for(auto& c:a)c=(wchar_t)towupper(c);
    if(a==L"CON"||a==L"NUL"||a==L"PRN"||a==L"AUX"||a==L"CONIN$"||a==L"CONOUT$")return false;
    return !(a.size()==4&&(a.starts_with(L"COM")||a.starts_with(L"LPT"))&&wcschr(L"0123456789¹²³",a[3]));
}
static constexpr DWORD reject=FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|0x40000|0x400000;
static bool disk(const Str& s){
    if(s.size()<3||s.size()>=MAX_PATH||s[1]!=L':'||s[2]!=L'\\'||towupper(s[0])<L'A'||towupper(s[0])>L'Z')return false;
    wchar_t target[1024]{};
    if(!QueryDosDeviceW(s.substr(0,2).c_str(),target,1024)||!Str(target).starts_with(L"\\Device\\HarddiskVolume"))return false;
    auto t=GetDriveTypeW(s.substr(0,3).c_str());
    return t==DRIVE_FIXED||t==DRIVE_REMOVABLE;
}
static bool check(HANDLE h,const Str& path,bool dir){
    BY_HANDLE_FILE_INFORMATION b{}; wchar_t dest[1024]{};
    if(GetFileType(h)!=FILE_TYPE_DISK||!GetFileInformationByHandle(h,&b)||(b.dwFileAttributes&reject)||
       bool(b.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=dir)return false;
    auto n=GetFinalPathNameByHandleW(h,dest,1024,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    return n&&n<1024&&_wcsicmp(dest,(L"\\\\?\\"+path).c_str())==0;
}
bool local(const Str& s,bool dir){
    if(!disk(s))return false;
    if(s.size()==3)return dir;
    size_t at=3;
    while(at<s.size()){
        auto end=s.find(L'\\',at); bool last=end==Str::npos;
        auto component=s.substr(at,end-at);
        if(!validName(component))return false;
        if(!_wcsicmp(component.c_str(),L"OneDrive")||!_wcsnicmp(component.c_str(),L"OneDrive - ",11)||
           !_wcsicmp(component.c_str(),L"iCloudDrive")||!_wcsicmp(component.c_str(),L"iCloud Photos"))return false;
        Str part=s.substr(0,end);
        DWORD a=GetFileAttributesW(part.c_str());
        if(a==INVALID_FILE_ATTRIBUTES||(a&reject))return false;
        Handle h(CreateFileW(part.c_str(),FILE_READ_ATTRIBUTES,7,nullptr,OPEN_EXISTING,
              FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OPEN_NO_RECALL,nullptr));
        if(!h||!check(h.h,part,dir||!last))return false;
        if(last)return true;
        at=end+1;
    }
    return false;
}
uint64_t modifiedTime(HANDLE file){
    FILETIME ft{};
    if(!GetFileTime(file,nullptr,nullptr,&ft))return 0;
    return (uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
}
bool unchanged(const Str& path,uint64_t modified){
    auto h=readFile(path);
    return h&&modified&&modifiedTime(h.h)==modified;
}
Handle readFile(const Str& s){
    if(!local(s))return Handle();
    Handle h(CreateFileW(s.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
          FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OPEN_NO_RECALL,nullptr));
    if(!h||!check(h.h,s,false))return Handle();
    return h;
}
}
