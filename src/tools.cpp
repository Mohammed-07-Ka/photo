#include "tools.h"
#include <shellapi.h>
#include <shlobj.h>
#include <winspool.h>
#include <commdlg.h>
#include <wrl/client.h>
namespace lp {
namespace {
struct Prompt{Str value,title;bool ar;};
INT_PTR CALLBACK promptProc(HWND w,UINT m,WPARAM a,LPARAM l){
    auto p=(Prompt*)GetWindowLongPtrW(w,DWLP_USER);
    if(m==WM_INITDIALOG){
        p=(Prompt*)l;SetWindowLongPtrW(w,DWLP_USER,l);
        SetWindowTextW(w,p->title.c_str());
        if(p->ar){
            SetDlgItemTextW(w,IDOK,L"موافق");SetDlgItemTextW(w,IDCANCEL,L"إلغاء");
        }
        SetDlgItemTextW(w,101,p->value.c_str());
        SendMessageW(GetDlgItem(w,101),EM_SETSEL,0,-1);return TRUE;
    }
    if(m!=WM_COMMAND||!p)return FALSE;
    if(LOWORD(a)==IDCANCEL){EndDialog(w,0);return TRUE;}
    if(LOWORD(a)!=IDOK)return FALSE;
    wchar_t s[512]{};
    if(GetWindowTextLengthW(GetDlgItem(w,101))>=511)return TRUE;
    GetWindowTextW(GetDlgItem(w,101),s,512);
    p->value=s;EndDialog(w,1);return TRUE;
}
}
Str input(HWND owner,const Str& title,Str value,bool ar){
    Prompt p{std::move(value),title,ar};
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(202),owner,promptProc,(LPARAM)&p)==1?p.value:Str{};
}
Str pick(HWND owner,bool folder,const Str& start,bool ar){
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dlg;
    ComPtr<IShellItem> initial,item;
    FILEOPENDIALOGOPTIONS opts{};
    auto pattern=imagePattern();
    COMDLG_FILTERSPEC filter{ar?L"كل الصور المدعومة":L"All Supported Images",pattern.c_str()};
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dlg)))||
       FAILED(dlg->GetOptions(&opts))||
       FAILED(dlg->SetOptions(opts|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR|
           FOS_DONTADDTORECENT|FOS_NODEREFERENCELINKS|(folder?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST)))||
       (!folder&&FAILED(dlg->SetFileTypes(1,&filter)))){
        MessageBoxW(owner,ar?L"تعذّر فتح نافذة الاختيار":L"Cannot open the Windows picker.",L"Local Photos",MB_ICONERROR);
        return {};
    }
    if(local(start,true)&&SUCCEEDED(SHCreateItemFromParsingName(start.c_str(),nullptr,IID_PPV_ARGS(&initial))))
        dlg->SetFolder(initial.Get());
    auto hr=dlg->Show(owner);
    if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
    PWSTR raw=nullptr;
    if(SUCCEEDED(hr)&&SUCCEEDED(dlg->GetResult(&item))&&SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&raw))){
        Str result(raw);CoTaskMemFree(raw);
        if(local(result,folder)&&(folder||supported(result)))return result;
    }
    MessageBoxW(owner,ar?L"اختر صورة مدعومة أو مجلدًا محليًا. تُرفض مسارات الشبكة والسحابة والروابط.":
        L"Select a supported local image or folder. Network, cloud and linked paths are blocked.",L"Local Photos",MB_ICONWARNING);
    return {};
}
// The shell may propose permanent deletion for large files or disabled bins.
// Veto that operation before it starts, even after the app's confirmation.
class RecycleOnly final:public IFileOperationProgressSink {
    LONG refs=1;
    using Item=IShellItem*;
public:
    bool recycled=false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id!=IID_IUnknown&&id!=IID_IFileOperationProgressSink)return E_NOINTERFACE;
        *out=static_cast<IFileOperationProgressSink*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef()override{return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release()override{auto n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags,Item)override{return flags&TSF_DELETE_RECYCLE_IF_POSSIBLE?S_OK:E_ABORT;}
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD,Item,HRESULT hr,Item binItem)override{
        recycled=SUCCEEDED(hr)&&binItem;return hr;
    }
    HRESULT STDMETHODCALLTYPE StartOperations()override{return S_OK;}
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD,Item,LPCWSTR)override{return E_ABORT;}
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD,Item,LPCWSTR,HRESULT,Item)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD,Item,Item,LPCWSTR)override{return E_ABORT;}
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD,Item,Item,LPCWSTR,HRESULT,Item)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD,Item,Item,LPCWSTR)override{return E_ABORT;}
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD,Item,Item,LPCWSTR,HRESULT,Item)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD,Item,LPCWSTR)override{return E_ABORT;}
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD,Item,LPCWSTR,LPCWSTR,DWORD,HRESULT,Item)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT,UINT)override{return S_OK;}
    HRESULT STDMETHODCALLTYPE ResetTimer()override{return S_OK;}
    HRESULT STDMETHODCALLTYPE PauseTimer()override{return S_OK;}
    HRESULT STDMETHODCALLTYPE ResumeTimer()override{return S_OK;}
};
bool recycle(HWND owner,const Str& file){
    if(!local(file)||GetDriveTypeW(file.substr(0,3).c_str())!=DRIVE_FIXED)return false;
    {
        Handle probe(CreateFileW(file.c_str(),DELETE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                     nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_OPEN_NO_RECALL,nullptr));
        if(!probe)return false;
    }
    IFileOperation* op=nullptr;IShellItem* item=nullptr;BOOL abort=TRUE;
    if(FAILED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&op))))return false;
    op->SetOwnerWindow(owner);
    // FOFX_RECYCLEONDELETE, no fallback to an explicit permanent delete.
    auto sink=new RecycleOnly;
    bool ok=SUCCEEDED(op->SetOperationFlags(0x00080000|FOF_ALLOWUNDO|FOF_WANTNUKEWARNING|FOF_SILENT|FOF_NOCONFIRMATION|FOF_NOERRORUI))&&
        SUCCEEDED(SHCreateItemFromParsingName(file.c_str(),nullptr,IID_PPV_ARGS(&item)))&&
        SUCCEEDED(op->DeleteItem(item,sink))&&SUCCEEDED(op->PerformOperations())&&
        SUCCEEDED(op->GetAnyOperationsAborted(&abort))&&!abort&&sink->recycled;
    if(item)item->Release();op->Release();sink->Release();return ok;
}
Str outputPath(const Str& src,const Str& type,bool replace){
    auto t=ext(src);
    if(replace&&(t==type||(jpeg(t)&&jpeg(type))||(type==L"tiff"&&t==L"tif")))return src;
    Str base=src.substr(0,src.find_last_of(L'.'));
    if(replace)return base+L"."+type;
    if(!local(parent(src),true))return {};
    for(int n=1;n<10000;n++){
        auto dest=base+L"-edited"+(n==1?Str{}:L"-"+std::to_wstring(n))+L"."+type;
        if(GetFileAttributesW(dest.c_str())==INVALID_FILE_ATTRIBUTES)return dest;
    }
    return {};
}
SaveResult saveEdited(HWND owner,const Frame& im,const Str& src,const Str& dest,bool replace,bool keep,uint64_t modified){
    const bool convert=replace&&src!=dest;
    if(replace&&!unchanged(src,modified))return SaveResult::failed;
    if(!save(im,src,dest,replace&&!convert,keep,replace?modified:0))return SaveResult::failed;
    if(convert){
        // Keep the verified output open against writes/deletion while the shell recycles the original.
        auto output=readFile(dest);
        if(!output||!unchanged(src,modified)||!recycle(owner,src))return SaveResult::originalKept;
    }
    return SaveResult::saved;
}
bool explore(const Str& p){
    if(!local(p))return false;
    auto id=ILCreateFromPathW(p.c_str());if(!id)return false;
    bool ok=SUCCEEDED(SHOpenFolderAndSelectItems(id,0,nullptr,0));ILFree(id);return ok;
}
static BITMAPINFO header(const Frame& im){
    BITMAPINFO b{};auto& h=b.bmiHeader;h.biSize=sizeof h;h.biWidth=im.w;h.biHeight=-LONG(im.h);
    h.biPlanes=1;h.biBitCount=32;return b;
}
bool clipboard(HWND w,const Str& path,const Picture& im){
    if(!OpenClipboard(w))return false;
    EmptyClipboard();
    auto put=[](UINT id,const void* a,size_t n,const void* b=nullptr,size_t size=0){
        HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,n+size);
        if(!g)return false;
        auto p=(BYTE*)GlobalLock(g);
        if(!p){GlobalFree(g);return false;}
        memcpy(p,a,n);if(b)memcpy(p+n,b,size);GlobalUnlock(g);
        if(SetClipboardData(id,g))return true;
        GlobalFree(g);return false;
    };
    DWORD zero=0;
    bool ok=put(RegisterClipboardFormatW(L"CanUploadToCloudClipboard"),&zero,sizeof zero)&&
        put(RegisterClipboardFormatW(L"CanIncludeInClipboardHistory"),&zero,sizeof zero);
    if(ok&&im){auto b=header(*im);ok=put(CF_DIB,&b.bmiHeader,sizeof b.bmiHeader,im->px.data(),im->px.size()*4);}
    else if(ok)ok=put(CF_UNICODETEXT,path.c_str(),(path.size()+1)*sizeof(wchar_t));
    CloseClipboard();return ok;
}
bool printLocal(HWND owner,const Frame& im){
    DWORD bytes=0,count=0;EnumPrintersW(PRINTER_ENUM_LOCAL,nullptr,2,nullptr,0,&bytes,&count);
    if(!bytes)return false;
    std::vector<BYTE> buf(bytes);
    if(!EnumPrintersW(PRINTER_ENUM_LOCAL,nullptr,2,buf.data(),bytes,&bytes,&count))return false;
    auto printers=(PRINTER_INFO_2W*)buf.data();
    for(DWORD i=0;i<count;i++){
        auto& p=printers[i];Str port=p.pPortName?p.pPortName:L"";
        if((p.Attributes&PRINTER_ATTRIBUTE_NETWORK)||(!port.starts_with(L"USB")&&!port.starts_with(L"LPT")))continue;
        if(MessageBoxW(owner,p.pPrinterName,L"Print • طباعة",MB_YESNO|MB_ICONQUESTION)!=IDYES)continue;
        HDC dc=CreateDCW(L"WINSPOOL",p.pPrinterName,nullptr,nullptr);if(!dc)return false;
        DOCINFOW info{};info.cbSize=sizeof info;info.lpszDocName=L"Local Photos";
        bool ok=StartDocW(dc,&info)>0&&StartPage(dc)>0;
        if(ok){
            int w=GetDeviceCaps(dc,HORZRES),h=GetDeviceCaps(dc,VERTRES);
            double k=std::min(double(w)/im.w,double(h)/im.h);int a=int(im.w*k),b=int(im.h*k);
            auto bi=header(im);SetStretchBltMode(dc,HALFTONE);
            ok=StretchDIBits(dc,(w-a)/2,(h-b)/2,a,b,0,0,im.w,im.h,im.px.data(),&bi,DIB_RGB_COLORS,SRCCOPY)>0&&EndPage(dc)>0;
        }
        if(ok)ok=EndDoc(dc)>0;else AbortDoc(dc);
        DeleteDC(dc);return ok;
    }
    return false;
}
static bool setRegValue(const Str& subkey,const wchar_t* name,const Str& value){
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,subkey.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)
        return false;
    LONG r=RegSetValueExW(key,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),
                          DWORD((value.size()+1)*sizeof(wchar_t)));
    RegCloseKey(key);
    return r==ERROR_SUCCESS;
}
static bool setRegDword(const Str& subkey,const wchar_t* name,DWORD value){
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,subkey.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)
        return false;
    LONG r=RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<const BYTE*>(&value),sizeof(value));
    RegCloseKey(key);
    return r==ERROR_SUCCESS;
}
static bool setRegNone(const Str& subkey,const wchar_t* name){
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,subkey.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)
        return false;
    LONG r=RegSetValueExW(key,name,0,REG_NONE,nullptr,0);
    RegCloseKey(key);
    return r==ERROR_SUCCESS;
}
static bool regStringEquals(const Str& subkey,const wchar_t* name,const Str& expected){
    wchar_t buf[MAX_PATH+16]{};
    DWORD bytes=sizeof(buf);
    if(RegGetValueW(HKEY_CURRENT_USER,subkey.c_str(),name,RRF_RT_REG_SZ,nullptr,buf,&bytes)!=ERROR_SUCCESS)
        return false;
    return expected==buf;
}
bool registerDefaultApp(HWND owner,const Str& currentPath,bool ar,bool silent){
    wchar_t buf[MAX_PATH]{};
    DWORD len=GetModuleFileNameW(nullptr,buf,MAX_PATH);
    if(!len||len>=MAX_PATH){
        if(!silent)MessageBoxW(owner,ar?L"تعذّر تحديد مسار البرنامج.":L"Could not locate LocalPhotos.exe.",L"Local Photos",MB_ICONWARNING);
        return false;
    }
    Str exe(buf,len);
    if(!local(exe)||(silent&&GetDriveTypeW(exe.substr(0,3).c_str())!=DRIVE_FIXED)){
        if(!silent)MessageBoxW(owner,ar?L"يجب تشغيل البرنامج من قرص محلي لتسجيله كتطبيق افتراضي.":
            L"Run Local Photos from a local drive to register it.",L"Local Photos",MB_ICONWARNING);
        return false;
    }
    const Str icon=L"\""+exe+L"\",0";
    const Str cmd=L"\""+exe+L"\" \"%1\"";
    const Str prog=L"Software\\Classes\\LocalPhotos.Image";
    const Str app=L"Software\\Classes\\Applications\\LocalPhotos.exe";
    const Str caps=L"Software\\LocalPhotos\\Capabilities";
    if(silent&&
       regStringEquals(prog+L"\\DefaultIcon",nullptr,icon)&&
       regStringEquals(caps+L"\\FileAssociations",L".dib",L"LocalPhotos.Image")&&
       regStringEquals(caps+L"\\FileAssociations",L".rle",L"LocalPhotos.Image")&&
       regStringEquals(caps+L"\\MimeAssociations",L"image/jpeg",L"LocalPhotos.Image"))
        return true;
    bool ok=setRegValue(prog,nullptr,L"Local Photos image")&&
        setRegValue(prog,L"FriendlyTypeName",L"Local Photos image")&&
        setRegDword(prog,L"ImageOptionFlags",1)&&
        setRegValue(prog+L"\\DefaultIcon",nullptr,icon)&&
        setRegValue(prog+L"\\shell\\open\\command",nullptr,cmd)&&
        setRegValue(app,L"FriendlyAppName",L"Local Photos")&&
        setRegValue(app+L"\\DefaultIcon",nullptr,icon)&&
        setRegValue(app+L"\\shell\\open\\command",nullptr,cmd)&&
        setRegValue(caps,L"ApplicationName",L"Local Photos")&&
        setRegValue(caps,L"ApplicationDescription",L"Offline image viewer")&&
        setRegValue(caps,L"ApplicationIcon",icon)&&
        setRegValue(L"Software\\RegisteredApplications",L"LocalPhotos",caps);
    static const wchar_t* const mimes[]={
        L"image/bmp",L"image/gif",L"image/jpeg",L"image/pjpeg",L"image/png",L"image/tiff",
        L"image/webp",L"image/x-icon",L"image/svg+xml",L"image/heic",L"image/heif",
        L"image/avif",L"image/vnd.ms-photo"
    };
    for(const wchar_t* mime:mimes){
        if(!ok)break;
        ok=setRegValue(caps+L"\\MimeAssociations",mime,L"LocalPhotos.Image");
    }
    for(const auto& e:imageExtensions()){
        if(!ok)break;
        const Str dot=L"."+e;
        ok=setRegValue(caps+L"\\FileAssociations",dot.c_str(),L"LocalPhotos.Image")&&
           setRegValue(app+L"\\SupportedTypes",dot.c_str(),L"")&&
           setRegNone(L"Software\\Classes\\"+dot+L"\\OpenWithProgids",L"LocalPhotos.Image");
    }
    if(!ok){
        if(!silent)MessageBoxW(owner,ar?L"تعذّر تسجيل الصيغ في حساب المستخدم.":
            L"Failed to register file associations in HKCU.",L"Local Photos",MB_ICONERROR);
        return false;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    if(silent)return true;
    if(!currentPath.empty()&&local(currentPath)&&supported(currentPath)){
        OPENASINFO info{};
        info.pcszFile=currentPath.c_str();
        info.oaifInFlags=OAIF_ALLOW_REGISTRATION|OAIF_REGISTER_EXT;
        SHOpenWithDialog(owner,&info);
    }else{
        MessageBoxW(owner,
            ar?L"تم تسجيل جميع الصيغ الـ 58 مع أيقونة Local Photos في Windows.\nاختر Local Photos الآن من:\nالإعدادات ← التطبيقات ← التطبيقات الافتراضية ← عارض الصور."
              :L"Registered all 58 image formats with Local Photos icon.\nChoose Local Photos now in:\nSettings > Apps > Default apps > Photo viewer.",
            L"Local Photos",MB_OK|MB_ICONINFORMATION|(ar?MB_RTLREADING|MB_RIGHT:0));
    }
    return true;
}
}
