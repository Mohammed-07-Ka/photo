#include "tools.h"
#include <shellapi.h>
#include <shlobj.h>
#include <winspool.h>
#include <commdlg.h>
namespace lp {
namespace {
struct Prompt{
    Str value,dir;
    bool ar;
    int browse;
    HWND box{},edit{};
    void fill(){
        SendMessageW(box,LB_RESETCONTENT,0,0);
        auto append=[&](const Str& s){SendMessageW(box,LB_ADDSTRING,0,(LPARAM)s.c_str());};
        if(dir.empty()){
            for(wchar_t c=L'A';c<=L'Z';++c){
                Str root=Str(1,c)+L":\\";
                if(local(root,true))append(root);
            }
        }else if(local(dir,true)){
            append(L"..");
            WIN32_FIND_DATAW fd{};
            auto h=FindFirstFileW(join(dir,L"*").c_str(),&fd);
            if(h!=INVALID_HANDLE_VALUE){
                std::vector<Str> names;
                do{
                    if(!validName(fd.cFileName)||fd.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|0x440000|FILE_ATTRIBUTE_HIDDEN))continue;
                    if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)names.push_back(Str(fd.cFileName)+L"\\");
                    else if(browse==1&&supported(fd.cFileName))names.push_back(fd.cFileName);
                }while(FindNextFileW(h,&fd));
                FindClose(h);
                std::sort(names.begin(),names.end(),[](const Str& a,const Str& b){
                    if(a.ends_with(L'\\')!=b.ends_with(L'\\'))return a.ends_with(L'\\');
                    return _wcsicmp(a.c_str(),b.c_str())<0;
                });
                for(auto& n:names)append(n);
            }
        }
        SetWindowTextW(edit,dir.c_str());
    }
};
INT_PTR CALLBACK promptProc(HWND w,UINT m,WPARAM a,LPARAM l){
    auto p=(Prompt*)GetWindowLongPtrW(w,DWLP_USER);
    if(m==WM_INITDIALOG){
        SetWindowTextW(w,(LPCWSTR)GetPropW(GetParent(w),L"LocalPromptTitle"));
        p=(Prompt*)l;SetWindowLongPtrW(w,DWLP_USER,l);
        p->edit=GetDlgItem(w,101);p->box=GetDlgItem(w,102);
        if(p->ar){
            SetDlgItemTextW(w,IDOK,L"موافق");SetDlgItemTextW(w,IDCANCEL,L"إلغاء");
        }
        if(p->browse)p->fill();
        else{ShowWindow(p->box,SW_HIDE);SetWindowTextW(p->edit,p->value.c_str());}
        SendMessageW(p->edit,EM_SETSEL,0,-1);return TRUE;
    }
    if(m!=WM_COMMAND||!p)return FALSE;
    if(LOWORD(a)==IDCANCEL){EndDialog(w,0);return TRUE;}
    if(LOWORD(a)==102&&(HIWORD(a)==LBN_DBLCLK||HIWORD(a)==LBN_SELCHANGE)){
        auto i=SendMessageW(p->box,LB_GETCURSEL,0,0);wchar_t n[512]{};
        if(i<0)return TRUE;
        SendMessageW(p->box,LB_GETTEXT,i,(LPARAM)n);
        Str s=n;
        if(s==L".."){
            if(HIWORD(a)==LBN_DBLCLK){p->dir=p->dir.size()==3?L"":parent(p->dir);p->fill();}
            return TRUE;
        }
        bool folder=s.ends_with(L'\\');
        if(folder&&!p->dir.empty())s.pop_back();
        Str path=p->dir.empty()?s:join(p->dir,s);
        SetWindowTextW(p->edit,path.c_str());
        if(HIWORD(a)!=LBN_DBLCLK)return TRUE;
        if(folder){p->dir=path;p->fill();return TRUE;}
    }else if(LOWORD(a)!=IDOK)return FALSE;
    wchar_t s[512]{};
    if(GetWindowTextLengthW(p->edit)>=511)return TRUE;
    GetWindowTextW(p->edit,s,512);
    if(p->browse&&!local(s,p->browse==2)){
        if(local(s,true)){p->dir=s;p->fill();}
        else MessageBeep(MB_ICONWARNING);
        return TRUE;
    }
    p->value=s;EndDialog(w,1);return TRUE;
}
}
Str input(HWND owner,const Str& title,Str value,bool ar,int browse){
    Prompt p{value,browse&&local(value,true)?value:Str{},ar,browse};
    // Resource templates keep keyboard navigation and DPI handling native.
    p.value=value;
    auto setTitle=title;
    SetPropW(owner,L"LocalPromptTitle",(HANDLE)setTitle.c_str());
    auto r=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(browse?201:202),owner,promptProc,(LPARAM)&p);
    RemovePropW(owner,L"LocalPromptTitle");
    return r==1?p.value:Str{};
}
bool recycle(HWND owner,const Str& file){
    if(!local(file))return false;
    IFileOperation* op=nullptr;IShellItem* item=nullptr;BOOL abort=TRUE;
    if(FAILED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&op))))return false;
    op->SetOwnerWindow(owner);
    // FOFX_RECYCLEONDELETE, no fallback to an explicit permanent delete.
    bool ok=SUCCEEDED(op->SetOperationFlags(0x00080000|FOF_ALLOWUNDO|FOF_WANTNUKEWARNING))&&
        SUCCEEDED(SHCreateItemFromParsingName(file.c_str(),nullptr,IID_PPV_ARGS(&item)))&&
        SUCCEEDED(op->DeleteItem(item,nullptr))&&SUCCEEDED(op->PerformOperations())&&
        SUCCEEDED(op->GetAnyOperationsAborted(&abort))&&!abort;
    if(item)item->Release();op->Release();return ok;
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
}
