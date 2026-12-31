#include "updater.h"
#include <bcrypt.h>
#include <winhttp.h>
#include <cstring>

namespace lp::update {
using View=std::wstring_view;
constexpr View latest=L"https://api.github.com/repos/Mohammed-07-Ka/Local_Photo/releases/latest";
constexpr View assets=L"https://github.com/Mohammed-07-Ka/Local_Photo/releases/download/";
constexpr size_t jsonLimit=256*1024,sumsLimit=16*1024,exeLimit=20*1024*1024;

using Version=std::array<unsigned,3>;
static bool version(View s,Version& v){
    if(s.starts_with(L'v'))s.remove_prefix(1);
    for(size_t i=0;i<v.size();++i){
        if(i&&!s.starts_with(L'.'))return false;
        if(i)s.remove_prefix(1);
        size_t n=0;
        unsigned x=0;
        while(n<s.size()&&s[n]>=L'0'&&s[n]<=L'9'){
            unsigned digit=s[n++]-L'0';
            if(x>(UINT_MAX-digit)/10)return false;
            x=x*10+digit;
        }
        if(!n||(n>1&&s[0]==L'0'))return false;
        v[i]=x;s.remove_prefix(n);
    }
    return s.empty();
}
bool newer(View current,View tag){
    Version a{},b{};
    return version(current,a)&&version(tag,b)&&a<b;
}

// Split the exact authority we will pass to the transport. No ports, userinfo,
// escapes in the authority, alternate separators or relative redirects.
static View authority(View url){
    constexpr View scheme=latest.substr(0,8);
    if(!url.starts_with(scheme)||url.size()>8192)return {};
    for(auto c:url)if(c<=32||c>=127||c==L'\\'||c==L'#'||c==L'@')return {};
    url.remove_prefix(scheme.size());
    auto slash=url.find(L'/');
    if(slash==View::npos)return {};
    auto host=url.substr(0,slash);
    for(View allowed:{L"api.github.com",L"github.com",L"release-assets.githubusercontent.com",L"objects.githubusercontent.com"})
        if(host==allowed)return host;
    return {};
}
bool allowedUrl(View url){return !authority(url).empty();}

static int hex(int c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}

// A bounded JSON cursor. Only root fields and direct asset members are collected.
// Unknown values are still validated, including nested metadata and number syntax.
struct Json {
    View s;
    void space(){s.remove_prefix(std::min(s.size(),s.find_first_not_of(L" \t\r\n")));}
    bool take(wchar_t c){
        space();if(!s.starts_with(c))return false;
        s.remove_prefix(1);return true;
    }
    bool string(Str& out){
        if(!take(L'"'))return false;
        out.clear();
        while(!s.empty()){
            wchar_t c=s.front();s.remove_prefix(1);
            if(c==L'"')return out.empty()||out.back()<0xd800||out.back()>0xdbff;
            if(c<32)return false;
            if(c==L'\\'){
                if(s.empty())return false;
                c=s.front();s.remove_prefix(1);
                if(c==L'u'){
                    if(s.size()<4)return false;
                    unsigned u=0;
                    for(auto digit:s.substr(0,4)){
                        int n=hex(digit);if(n<0)return false;
                        u=u*16+n;
                    }
                    c=wchar_t(u);s.remove_prefix(4);
                }else{
                    auto i=View(L"\"\\/bfnrt").find(c);
                    if(i==View::npos)return false;
                    c=L"\"\\/\b\f\n\r\t"[i];
                }
            }
            bool high=!out.empty()&&out.back()>=0xd800&&out.back()<=0xdbff;
            if(high!=(c>=0xdc00&&c<=0xdfff))return false;
            out+=c;
        }
        return false;
    }
    bool digits(){
        auto start=s.size();
        while(!s.empty()&&s.front()>=L'0'&&s.front()<=L'9')s.remove_prefix(1);
        return s.size()!=start;
    }
    bool skip(unsigned depth){
        space();if(depth>24||s.empty())return false;
        Str key;
        if(s.front()==L'"')return string(key);
        if(s.front()==L'{'||s.front()==L'['){
            bool object=s.front()==L'{';s.remove_prefix(1);
            wchar_t end=object?L'}':L']';
            if(take(end))return true;
            do{
                if(object&&(!string(key)||!take(L':')))return false;
                if(!skip(depth+1))return false;
            }while(take(L','));
            return take(end);
        }
        for(View literal:{L"null",L"true",L"false"})
            if(s.starts_with(literal)){s.remove_prefix(literal.size());return true;}
        if(s.starts_with(L'-'))s.remove_prefix(1);
        if(s.starts_with(L'0'))s.remove_prefix(1);
        else if(!digits())return false;
        if(s.starts_with(L'.')){s.remove_prefix(1);if(!digits())return false;}
        if(s.starts_with(L'e')||s.starts_with(L'E')){
            s.remove_prefix(1);
            if(s.starts_with(L'-')||s.starts_with(L'+'))s.remove_prefix(1);
            if(!digits())return false;
        }
        return true;
    }
    template<class Field> bool object(Field field){
        if(!take(L'{'))return false;
        if(take(L'}'))return true;
        Str key;
        do{
            if(!string(key)||!take(L':')||!field(key))return false;
        }while(take(L','));
        return take(L'}');
    }
    bool asset(Release& r){
        Str name,url;
        bool named=false,linked=false;
        if(!object([&](View key){
            if(key==L"name")return !named&&(named=string(name));
            if(key==L"browser_download_url")return !linked&&(linked=string(url));
            return skip(3);
        }))return false;
        if(name!=L"LocalPhotos.exe"&&name!=L"SHA256SUMS.txt")return true;
        Str& dest=name==L"LocalPhotos.exe"?r.exe:r.sums;
        if(!dest.empty()||!allowedUrl(url))return false;
        dest=std::move(url);return true;
    }
    bool release(Release& r){
        bool tag=false,draft=false,pre=false,list=false;
        if(!object([&](View key){
            if(key==L"tag_name")return !tag&&(tag=string(r.tag));
            if(key==L"draft"||key==L"prerelease"){
                bool& seen=key==L"draft"?draft:pre;
                space();if(seen||!s.starts_with(L"false"))return false;
                seen=true;s.remove_prefix(5);return true;
            }
            if(key!=L"assets")return skip(1);
            if(list||!take(L'['))return false;
            list=true;
            if(take(L']'))return true;
            do{if(!asset(r))return false;}while(take(L','));
            return take(L']');
        }))return false;
        space();Version v{};
        if(!s.empty()||!tag||!draft||!pre||!list||!version(r.tag,v))return false;
        Str prefix=Str(assets)+r.tag+L"/";
        return (r.exe.empty()||r.exe==prefix+L"LocalPhotos.exe")&&
               (r.sums.empty()||r.sums==prefix+L"SHA256SUMS.txt");
    }
};

bool parseRelease(std::string_view json,Release& release){
    release={};
    if(json.empty()||json.size()>jsonLimit)return false;
    Str text(json.size(),0);
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,json.data(),int(json.size()),text.data(),int(text.size()));
    if(!size)return false;
    text.resize(size);
    Release r;
    if(!Json{text}.release(r))return false;
    release=std::move(r);return true;
}

bool checksum(std::string_view sums,Digest& digest){
    if(sums.size()>sumsLimit)return false;
    bool found=false;
    constexpr std::string_view suffix="  LocalPhotos.exe";
    while(!sums.empty()){
        auto line=sums.substr(0,sums.find('\n'));
        sums.remove_prefix(std::min(sums.size(),line.size()+1));
        if(line.ends_with('\r'))line.remove_suffix(1);
        if(!line.ends_with(suffix))continue;
        if(found||line.size()!=64+suffix.size())return false;
        for(size_t i=0;i<digest.size();++i){
            int a=hex(line[2*i]),b=hex(line[2*i+1]);
            if(a<0||b<0)return false;
            digest[i]=static_cast<unsigned char>(16*a+b);
        }
        found=true;
    }
    return found;
}
bool equal(const Digest& a,const Digest& b){
    volatile unsigned diff=0;
    for(size_t i=0;i<a.size();++i)diff=diff|(a[i]^b[i]);
    return diff==0;
}
bool x64Image(std::string_view bytes){
    if(bytes.size()<sizeof(IMAGE_DOS_HEADER)||bytes.size()>exeLimit||!bytes.starts_with("MZ"))return false;
    DWORD offset;
    std::memcpy(&offset,bytes.data()+offsetof(IMAGE_DOS_HEADER,e_lfanew),sizeof offset);
    IMAGE_NT_HEADERS64 nt{};
    if(offset<sizeof(IMAGE_DOS_HEADER)||offset+sizeof nt>bytes.size())return false;
    std::memcpy(&nt,bytes.data()+offset,sizeof nt);
    return nt.Signature==IMAGE_NT_SIGNATURE&&nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&
           nt.FileHeader.NumberOfSections&&nt.FileHeader.SizeOfOptionalHeader==sizeof nt.OptionalHeader&&
           (nt.FileHeader.Characteristics&(IMAGE_FILE_EXECUTABLE_IMAGE|IMAGE_FILE_DLL))==IMAGE_FILE_EXECUTABLE_IMAGE&&
           nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC;
}

struct Internet {
    HINTERNET h;
    ~Internet(){if(h)WinHttpCloseHandle(h);}
};

// One outstanding operation at a time. Only the worker touches HTTP handles.
// Wait for the final callback before releasing its context or read buffer.
struct Request {
    HINTERNET h;
    Handle done{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    Handle closed{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    bool armed=false;
    DWORD bytes=0;
    static void CALLBACK notify(HINTERNET,DWORD_PTR context,DWORD status,void*,DWORD size){
        auto& r=*reinterpret_cast<Request*>(context);
        if(status==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING){SetEvent(r.closed.h);return;}
        if(status==WINHTTP_CALLBACK_STATUS_HANDLE_CREATED)return;
        r.bytes=status==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR?MAXDWORD:size;
        SetEvent(r.done.h);
    }
    bool init(){
        DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
        DWORD_PTR context=reinterpret_cast<DWORD_PTR>(this);
        if(!h||!done||!closed||
           !WinHttpSetOption(h,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof disabled)||
           !WinHttpSetOption(h,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof context))return false;
        constexpr DWORD flags=WINHTTP_CALLBACK_FLAG_HANDLES|WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE|
            WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE|WINHTTP_CALLBACK_STATUS_READ_COMPLETE|WINHTTP_CALLBACK_STATUS_REQUEST_ERROR;
        armed=WinHttpSetStatusCallback(h,notify,flags,0)!=WINHTTP_INVALID_STATUS_CALLBACK;
        return armed;
    }
    bool wait(HANDLE cancel,ULONGLONG deadline){
        HANDLE events[]={cancel,done.h};
        auto now=GetTickCount64();
        return now<deadline&&WaitForMultipleObjects(2,events,FALSE,DWORD(deadline-now))==WAIT_OBJECT_0+1&&bytes!=MAXDWORD;
    }
    ~Request(){
        if(h)WinHttpCloseHandle(h);
        if(armed)WaitForSingleObject(closed.h,INFINITE);
    }
};

static bool fetch(Str url,size_t limit,HANDLE cancel,std::string& text,HANDLE file=nullptr){
    const auto deadline=GetTickCount64()+(file?90000:15000);
    Internet session{WinHttpOpen(L"LocalPhotos/" LP_VERSION,WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,WINHTTP_FLAG_ASYNC)};
    if(!session.h||!WinHttpSetTimeouts(session.h,2500,3000,3000,5000))return false;
    char buffer[32768];
    for(int hops=0;hops<=5;++hops){
        auto host=authority(url);
        if(host.empty()||WaitForSingleObject(cancel,0)!=WAIT_TIMEOUT)return false;
        Internet connection{WinHttpConnect(session.h,Str(host).c_str(),INTERNET_DEFAULT_HTTPS_PORT,0)};
        if(!connection.h)return false;
        const auto path=host.data()+host.size();
        Request req{WinHttpOpenRequest(connection.h,L"GET",path,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
        if(!req.init()||!WinHttpSendRequest(req.h,nullptr,0,nullptr,0,0,reinterpret_cast<DWORD_PTR>(&req))||
           !req.wait(cancel,deadline)||!WinHttpReceiveResponse(req.h,nullptr)||!req.wait(cancel,deadline))return false;
        DWORD status=0,len=sizeof status;
        if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr))return false;
        if(status==301||status==302||status==303||status==307||status==308){
            wchar_t next[8193];len=sizeof next;
            if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_LOCATION,nullptr,next,&len,nullptr))return false;
            url.assign(next,len/sizeof(wchar_t));
            continue;
        }
        if(status!=200)return false;
        size_t total=0;
        for(;;){
            DWORD count=DWORD(std::min(sizeof buffer,limit-total+1));
            if(!WinHttpReadData(req.h,buffer,count,nullptr)||!req.wait(cancel,deadline))return false;
            if(!req.bytes)return total!=0;
            total+=req.bytes;
            if(total>limit)return false;
            if(file){
                DWORD written=0;
                if(!WriteFile(file,buffer,req.bytes,&written,nullptr)||written!=req.bytes)return false;
            }else text.append(buffer,req.bytes);
        }
    }
    return false;
}

static Str executable(){
    wchar_t path[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n||n+4>=MAX_PATH||!local(path)||_wcsicmp(name(path).c_str(),L"LocalPhotos.exe"))return {};
    return path;
}
static bool removeLocal(const Str& path){
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND;
    return local(path)&&DeleteFileW(path.c_str());
}
void cleanup(){
    auto exe=executable();
    if(!exe.empty())removeLocal(exe+L".old");
}

struct Package {
    Handle guard{CreateMutexW(nullptr,FALSE,L"Local\\LocalPhotos.Install")};
    bool exclusive=guard&&GetLastError()!=ERROR_ALREADY_EXISTS;
    Str exe=executable(),temp=exe+L".new",old=exe+L".old";
    HANDLE file=INVALID_HANDLE_VALUE;
    bool owned=false;
    ~Package(){
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
        if(owned)DeleteFileW(temp.c_str());
    }
    bool verify(const Digest& expected){
        // Deny other writers from verification through the rename.
        file=CreateFileW(temp.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OPEN_NO_RECALL,nullptr);
        LARGE_INTEGER size{};
        if(file==INVALID_HANDLE_VALUE||!local(temp)||!GetFileSizeEx(file,&size)||
           size.QuadPart<=0||size.QuadPart>LONGLONG(exeLimit))return false;
        Digest actual{};
        BCRYPT_ALG_HANDLE provider{};
        BCRYPT_HASH_HANDLE hash{};
        bool ok=BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0&&
                BCryptCreateHash(provider,&hash,nullptr,0,nullptr,0,0)==0;
        unsigned char data[65536];
        for(DWORD total=0;ok&&total<size.LowPart;){
            DWORD n=0;
            ok=ReadFile(file,data,sizeof data,&n,nullptr)&&n&&
               (total||x64Image({reinterpret_cast<char*>(data),n}))&&BCryptHashData(hash,data,n,0)==0;
            total+=n;
        }
        ok=ok&&BCryptFinishHash(hash,actual.data(),ULONG(actual.size()),0)==0&&equal(actual,expected);
        if(hash)BCryptDestroyHash(hash);
        if(provider)BCryptCloseAlgorithmProvider(provider,0);
        return ok;
    }
    bool sameFile()const{
        if(!local(temp))return false;
        Handle current=readFile(temp);
        BY_HANDLE_FILE_INFORMATION a{},b{};
        return current&&GetFileInformationByHandle(file,&a)&&GetFileInformationByHandle(current.h,&b)&&
               a.nNumberOfLinks==1&&a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&
               a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow;
    }
};

State Updater::prepare(){
    auto p=std::make_unique<Package>();
    if(!p->exclusive||p->exe.empty()||!local(parent(p->exe),true)||
       (GetFileAttributesW(p->exe.c_str())&FILE_ATTRIBUTE_READONLY)||!removeLocal(p->temp))return State::FolderError;
    Digest expected{};
    {
        Handle output(CreateFileW(p->temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!output)return State::FolderError;
        p->owned=true;
        std::string sums;
        if(!fetch(release.sums,sumsLimit,cancel,sums))return State::DownloadError;
        if(!checksum(sums,expected))return State::VerifyError;
        if(!fetch(release.exe,exeLimit,cancel,sums,output.h))return State::DownloadError;
        if(!FlushFileBuffers(output.h))return State::FolderError;
    }
    PostMessageW(window,message,WPARAM(State::Verifying),0);
    if(!p->verify(expected))return State::VerifyError;
    package=std::move(p);
    return State::Ready;
}

bool Updater::install(const Str& image){
    if(state!=State::Ready||!package)return false;
    auto p=std::move(package);
    const auto& exe=p->exe;
    state=State::FolderError;
    if(!local(exe)||!p->sameFile()||!removeLocal(p->old))return false;
    // local() only admits absolute files without quotes or trailing backslashes.
    Str command=L"\""+exe+L"\"";
    if(!image.empty()&&local(image)&&supported(image))command+=L" \""+image+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof startup;
    PROCESS_INFORMATION process{};
    if(!MoveFileExW(exe.c_str(),p->old.c_str(),MOVEFILE_REPLACE_EXISTING))return false;
    if(MoveFileExW(p->temp.c_str(),exe.c_str(),MOVEFILE_REPLACE_EXISTING)){
        p->owned=false;
        if(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)){
            CloseHandle(process.hThread);CloseHandle(process.hProcess);return true;
        }
        // Windows cannot replace the destination while our verification handle is open.
        CloseHandle(p->file);p->file=INVALID_HANDLE_VALUE;
    }
    // Also roll back if Windows could not load the replacement.
    state=MoveFileExW(p->old.c_str(),exe.c_str(),MOVEFILE_REPLACE_EXISTING)?State::InstallError:State::RecoveryError;
    return false;
}

constexpr auto settings=L"Software\\LocalPhotos";
static bool saveValue(const wchar_t* key,DWORD type,const void* data,DWORD size){
    HKEY h{};
    if(RegCreateKeyExW(HKEY_CURRENT_USER,settings,0,nullptr,0,KEY_SET_VALUE,nullptr,&h,nullptr)!=ERROR_SUCCESS)return false;
    auto status=RegSetValueExW(h,key,0,type,static_cast<const BYTE*>(data),size);
    RegCloseKey(h);return status==ERROR_SUCCESS;
}
static bool claimCheck(bool manual){
    // Serialize the timestamp across concurrent launches, including failed requests.
    Handle guard(CreateMutexW(nullptr,FALSE,L"Local\\LocalPhotos.Check"));
    if(!guard||GetLastError()==ERROR_ALREADY_EXISTS)return false;
    FILETIME ft{};GetSystemTimeAsFileTime(&ft);
    uint64_t now=((uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/10000000-11644473600ULL;
    uint64_t last=0;
    DWORD size=sizeof last;
    auto result=RegGetValueW(HKEY_CURRENT_USER,settings,L"LastUpdateCheck",RRF_RT_REG_QWORD,nullptr,&last,&size);
    if(!manual){
        if(result!=ERROR_FILE_NOT_FOUND&&result!=ERROR_SUCCESS)return false;
        if(last>now||now-last<86400)return false;
    }
    return saveValue(L"LastUpdateCheck",REG_QWORD,&now,sizeof now)||manual;
}

Updater::Updater()=default;
Updater::~Updater(){stop();}
void Updater::startup(HWND w){
    window=w;
    DWORD value=1,size=sizeof value;
    auto result=RegGetValueW(HKEY_CURRENT_USER,settings,L"AutoUpdateCheck",RRF_RT_REG_DWORD,nullptr,&value,&size);
    automatic=result==ERROR_FILE_NOT_FOUND||(result==ERROR_SUCCESS&&value!=0);
    if(automatic)check(false);
}
bool Updater::toggle(){
    DWORD value=!automatic;
    if(!window||!saveValue(L"AutoUpdateCheck",REG_DWORD,&value,sizeof value))return false;
    automatic=!automatic;
    if(!automatic&&!requested&&worker.joinable()&&state==State::Hidden)SetEvent(cancel);
    return true;
}
void Updater::later(){
    if(!window||worker.joinable())return;
    if(!release.tag.empty())saveValue(L"SkippedVersion",REG_SZ,release.tag.c_str(),DWORD((release.tag.size()+1)*sizeof(wchar_t)));
    package.reset();release={};state=State::Hidden;
}
State Updater::query(){
    std::string json;
    if(!fetch(Str(latest),jsonLimit,cancel,json)||!parseRelease(json,found))return State::CheckError;
    return found.direct()&&newer(LP_VERSION,found.tag)?State::Available:State::Current;
}
void Updater::check(bool manual){
    if(!window||state==State::Downloading||state==State::Verifying||state==State::Ready)return;
    requested=manual;
    if(worker.joinable()||!claimCheck(manual))return;
    release={};state=State::Hidden;
    start(false);
}
void Updater::download(){
    if(!window||worker.joinable()||package||!release.direct())return;
    state=State::Downloading;
    start(true);
}
void Updater::start(bool downloading){
    const State error=downloading?State::DownloadError:State::CheckError;
    try{
        cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(cancel){
            worker=std::thread([this,downloading,error]{
                State result=error;
                try{result=downloading?prepare():query();}catch(...){}
                PostMessageW(window,message,WPARAM(result),0);
            });
            return;
        }
    }catch(...){}
    PostMessageW(window,message,WPARAM(error),0);
}
void Updater::join(){
    if(worker.joinable())worker.join();
    if(cancel){CloseHandle(cancel);cancel=nullptr;}
}
void Updater::stop(){
    if(cancel)SetEvent(cancel);
    join();package.reset();window=nullptr;
}
State Updater::complete(State result){
    if(result==State::Verifying)return state=result;
    join();
    if(result==State::Current||result==State::CheckError||result==State::Available){
        bool manual=requested;requested=false;
        if(result!=State::Available){
            if(result==State::Current){state=State::Hidden;release={};}
            return manual?result:State::Hidden;
        }
        if(!manual){
            wchar_t skipped[40]{};
            DWORD size=sizeof skipped;
            if(!automatic||(RegGetValueW(HKEY_CURRENT_USER,settings,L"SkippedVersion",RRF_RT_REG_SZ,nullptr,skipped,&size)==ERROR_SUCCESS&&
                found.tag==skipped))return State::Hidden;
        }
        release=std::move(found);
    }
    return state=result;
}
}
