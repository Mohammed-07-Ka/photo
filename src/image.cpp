#include "image.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <webp/encode.h>
#include <cmath>
#include <limits>
namespace lp {
bool isRawExt(const Str& t){
    static const Str raw=L"|3fr|ari|arw|bay|cap|cr2|cr3|crw|dcs|dcr|drf|eip|erf|fff|iiq|k25|kdc|mef|mos|mrw|nef|nrw|orf|ori|pef|ptx|pxn|raf|raw|rw2|rwl|sr2|srf|srw|x3f|dng|";
    return raw.find(L"|"+t+L"|")!=Str::npos;
}
// Signed Microsoft system RAW decoders (Vendor = GUID_VendorMicrosoft).
static const CLSID CLSID_MsRawImageDecoder={0x41945702,0x8302,0x44A6,{0x94,0x45,0xAC,0x98,0xE8,0xAF,0xA0,0x86}};
static const CLSID CLSID_MsCameraRawDecoder={0x5FDD51E2,0xA9D0,0x44CE,{0x8C,0x8D,0x16,0x2B,0xA0,0xC5,0x91,0xA0}};
using Microsoft::WRL::ComPtr;
template<class T>using Com=ComPtr<T>;
struct Mapping {
    Handle h,map;
    BYTE* data=nullptr;
    DWORD size=0;
    Mapping(const Str& path):h(readFile(path)){
        LARGE_INTEGER n{};
        if(!h||!GetFileSizeEx(h.h,&n)||n.QuadPart<=0||n.QuadPart>1024ll*1024*1024)return;
        map.h=CreateFileMappingW(h.h,nullptr,PAGE_READONLY,0,0,nullptr);
        if(map){size=n.LowPart;data=(BYTE*)MapViewOfFile(map.h,FILE_MAP_READ,0,0,0);}
    }
    ~Mapping(){if(data)UnmapViewOfFile(data);}
};
struct Value:PROPVARIANT{
    Value(IWICMetadataQueryReader* q,const Str& key){
        PropVariantInit(this);
        if(q)q->GetMetadataByName(key.c_str(),this);
    }
    ~Value(){PropVariantClear(this);}
    UINT number(UINT def=0)const{
        if(vt==VT_UI2)return uiVal;
        if(vt==VT_UI1)return bVal;
        if(vt==VT_UI4)return ulVal;
        return def;
    }
    static double frac(ULARGE_INTEGER x){return double(x.LowPart)/std::max(1u,(unsigned)x.HighPart);}
    Str text()const{
        if(vt==VT_LPSTR&&pszVal){
            Str s;for(auto p=pszVal;*p&&s.size()<100;p++)s+=wchar_t((unsigned char)*p);return s;
        }
        if(vt==VT_LPWSTR&&pwszVal)return Str(pwszVal).substr(0,100);
        wchar_t b[60]{};
        if(vt==VT_UI8){swprintf(b,60,L"%.5g",frac(uhVal));return b;}
        if(vt==(VT_VECTOR|VT_UI8)&&cauh.cElems==3){
            auto p=cauh.pElems;swprintf(b,60,L"%.6f",frac(p[0])+frac(p[1])/60+frac(p[2])/3600);return b;
        }
        return number()?std::to_wstring(number()):L"";
    }
};
static Str tag(int n){return L"/{ushort="+std::to_wstring(n)+L"}";}
static void metadata(Frame& out,IWICMetadataQueryReader* q,const Str& root){
    auto ex=root+L"/exif";
    auto line=[&](const wchar_t* lab,Str v){if(!v.empty())out.info+=Str(lab)+L"  "+v+L"\n";};
    line(L"Camera",Value(q,root+tag(272)).text());
    line(L"Lens",Value(q,ex+tag(42036)).text());
    line(L"Date",Value(q,ex+tag(36867)).text());
    line(L"ISO",Value(q,ex+tag(34855)).text());
    line(L"f/",Value(q,ex+tag(33437)).text());
    line(L"sec",Value(q,ex+tag(33434)).text());
    line(L"mm",Value(q,ex+tag(37386)).text());
    line(L"Orientation",Value(q,root+tag(274)).text());
    auto g=root+L"/gps";
    auto lat=Value(q,g+tag(2)).text(),lon=Value(q,g+tag(4)).text();
    if(!lat.empty()&&!lon.empty())out.gps=lat+Value(q,g+tag(1)).text()+L"  "+lon+Value(q,g+tag(3)).text();
}
static bool factory(Com<IWICImagingFactory>& f){
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)));
}
static bool openWic(IWICImagingFactory* f,Mapping& m,const Str& t,Com<IWICBitmapDecoder>& d){
    Com<IWICStream> stream;
    if(!m.data||FAILED(f->CreateStream(&stream))||FAILED(stream->InitializeFromMemory(m.data,m.size)))return false;
    const CLSID* cls=nullptr;
    if(t==L"jpg"||t==L"jpeg"||t==L"jpe"||t==L"jfif")cls=&CLSID_WICJpegDecoder;
    if(t==L"png")cls=&CLSID_WICPngDecoder;
    if(t==L"gif")cls=&CLSID_WICGifDecoder;
    if(t==L"bmp")cls=&CLSID_WICBmpDecoder;
    if(t==L"tiff"||t==L"tif")cls=&CLSID_WICTiffDecoder;
    if(t==L"ico")cls=&CLSID_WICIcoDecoder;
    if(t==L"wdp"||t==L"hdp"||t==L"jxr")cls=&CLSID_WICWmpDecoder;
    if(cls)return SUCCEEDED(CoCreateInstance(*cls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d)))&&
        SUCCEEDED(d->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand));
    if(isRawExt(t)){
        for(const CLSID* rawCls:{&CLSID_MsRawImageDecoder,&CLSID_MsCameraRawDecoder}){
            d.Reset();
            if(SUCCEEDED(CoCreateInstance(*rawCls,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d)))&&
               SUCCEEDED(d->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand)))return true;
            LARGE_INTEGER zero{};
            IStream* rawStream=stream.Get();
            rawStream->Seek(zero,STREAM_SEEK_SET,nullptr);
        }
        d.Reset();
    }
    return SUCCEEDED(f->CreateDecoderFromStream(stream.Get(),&GUID_VendorMicrosoft,WICDecodeMetadataCacheOnDemand,&d));
}
static bool pixels(IWICImagingFactory* f,Com<IWICBitmapSource> b,Frame& out,UINT edge){
    UINT w=0,h=0;
    if(FAILED(b->GetSize(&w,&h))||!w||!h||uint64_t(w)*h>100000000)return false;
    out.sourceW=w;out.sourceH=h;
    if(edge&&std::max(w,h)>edge){
        double k=double(edge)/std::max(w,h);
        w=std::max(1u,UINT(w*k));h=std::max(1u,UINT(h*k));
        Com<IWICBitmapScaler> scaled;
        if(FAILED(f->CreateBitmapScaler(&scaled))||FAILED(scaled->Initialize(b.Get(),w,h,WICBitmapInterpolationModeLinear)))return false;
        b=scaled;
    }
    Com<IWICFormatConverter> cv;
    if(!out.allocate(w,h)||FAILED(f->CreateFormatConverter(&cv))||
        FAILED(cv->Initialize(b.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    return SUCCEEDED(cv->CopyPixels(nullptr,w*4,w*h*4,(BYTE*)out.px.data()));
}
static bool gif(IWICImagingFactory* f,IWICBitmapDecoder* d,Frame& out,UINT index,const Picture& prev){
    Com<IWICMetadataQueryReader> meta;
    if(FAILED(d->GetMetadataQueryReader(&meta)))return false;
    UINT w=Value(meta.Get(),L"/logscrdesc/Width").number(),h=Value(meta.Get(),L"/logscrdesc/Height").number();
    if(!out.allocate(w,h))return false;
    out.sourceW=w;out.sourceH=h;out.gif=true;
    out.gifIndex=index;
    UINT start=0;
    if(prev&&prev->gif&&prev->gifIndex+1==index&&prev->modified==out.modified&&prev->w==w&&prev->h==h){
        start=index;
        out.px=prev->px;
        if(prev->disposal==3)out.px=prev->restore;
        else if(prev->disposal==2){
            for(UINT j=0;j<prev->frameH;j++)
                std::fill_n(out.px.begin()+(prev->top+j)*w+prev->left,prev->frameW,0u);
        }
    }
    for(UINT i=start;i<=index;i++){
        Com<IWICBitmapFrameDecode> b;Com<IWICMetadataQueryReader> q;
        if(FAILED(d->GetFrame(i,&b))||FAILED(b->GetMetadataQueryReader(&q)))return false;
        UINT x=Value(q.Get(),L"/imgdesc/Left").number(),y=Value(q.Get(),L"/imgdesc/Top").number();
        UINT disp=Value(q.Get(),L"/grctlext/Disposal").number();
        Frame sub;
        if(!pixels(f,b,sub,0)||x+sub.w>w||y+sub.h>h)return false;
        if(i<index&&disp==3)continue;
        if(i==index){
            out.disposal=disp;out.left=x;out.top=y;out.frameW=sub.w;out.frameH=sub.h;
            if(disp==3)out.restore=out.px;
        }
        for(UINT j=0;j<sub.h;j++)for(UINT k=0;k<sub.w;k++){
            auto& dst=out.px[(j+y)*w+k+x];auto c=sub.px[j*sub.w+k];
            if(i<index&&disp==2)dst=0;else if(c>>24)dst=c;
        }
        out.delay=std::max(20u,Value(q.Get(),L"/grctlext/Delay").number(10)*10);
    }
    return true;
}
Picture decode(const Str& path,unsigned index,unsigned edge,bool dimensionsOnly,Picture previous)try{
    if(!supported(path))return {};
    Mapping m(path);if(!m.data)return {};
    auto t=ext(path);auto out=std::make_shared<Frame>();Com<IWICImagingFactory> f;
    if(!factory(f))return {};
    if(t==L"svg"){
        if(!svgDecode(m.data,m.size,edge,dimensionsOnly,*out))return {};
    }else if(t==L"webp"||t==L"qoi"||t==L"tga"){
        if(!rawDecode(m.data,m.size,t,*out))return {};
        out->sourceW=out->w;out->sourceH=out->h;
        if(edge&&std::max(out->w,out->h)>edge){
            Com<IWICBitmap> src;
            if(FAILED(f->CreateBitmapFromMemory(out->w,out->h,GUID_WICPixelFormat32bppBGRA,out->w*4,out->w*out->h*4,(BYTE*)out->px.data(),&src)))return {};
            auto thumbnail=std::make_shared<Frame>();
            if(!pixels(f.Get(),src,*thumbnail,edge))return {};
            out=thumbnail;
        }
    }else if((t==L"heic"||t==L"heif"||t==L"avif")&&heifDecode(m.data,m.size,index,dimensionsOnly,*out)){
        if(!edge&&!dimensionsOnly){out->histogram();}
        if(edge&&!dimensionsOnly&&std::max(out->w,out->h)>edge){
            Com<IWICBitmap> src;
            if(FAILED(f->CreateBitmapFromMemory(out->w,out->h,GUID_WICPixelFormat32bppBGRA,out->w*4,out->w*out->h*4,(BYTE*)out->px.data(),&src)))return {};
            auto thumbnail=std::make_shared<Frame>();
            if(!pixels(f.Get(),src,*thumbnail,edge))return {};
            thumbnail->count=out->count;
            out=thumbnail;
        }
    }else{
        Com<IWICBitmapDecoder> d;
        if(!openWic(f.Get(),m,t,d)||FAILED(d->GetFrameCount(&out->count))||index>=out->count||out->count>65535)return {};
        if(t==L"gif"&&!edge&&!dimensionsOnly){
            FILETIME ft{};GetFileTime(m.h.h,nullptr,nullptr,&ft);
            out->modified=(uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
            if(!gif(f.Get(),d.Get(),*out,index,previous))return {};
        }else{
            Com<IWICBitmapFrameDecode> b;Com<IWICMetadataQueryReader> q;
            if(t==L"ico"){
                uint64_t best=0;
                for(UINT i=0;i<out->count;i++){Com<IWICBitmapFrameDecode> part;UINT w=0,h=0;
                    if(SUCCEEDED(d->GetFrame(i,&part))&&SUCCEEDED(part->GetSize(&w,&h))&&uint64_t(w)*h>best){best=uint64_t(w)*h;index=i;}}
                out->count=1;
            }
            if(FAILED(d->GetFrame(index,&b)))return {};
            b->GetMetadataQueryReader(&q);
            Str root=(t==L"tif"||t==L"tiff")?L"/ifd":L"/app1/ifd";
            UINT orient=Value(q.Get(),root+tag(274)).number(1);
            if(orient<1||orient>8)orient=1;
            if(!edge&&!dimensionsOnly)metadata(*out,q.Get(),root);
            Com<IWICBitmapSource> src=b;
            if(orient!=1){
                const unsigned transforms[]={0,0,8,2,16,9,1,17,3};
                Com<IWICBitmapFlipRotator> flip;
                if(FAILED(f->CreateBitmapFlipRotator(&flip))||FAILED(flip->Initialize(b.Get(),WICBitmapTransformOptions(transforms[orient]))))return {};
                src=flip;
            }
            if(dimensionsOnly){
                if(FAILED(src->GetSize(&out->sourceW,&out->sourceH)))return {};
                return out;
            }
            if(!pixels(f.Get(),src,*out,edge))return {};
        }
    }
    if(!edge&&!dimensionsOnly)out->histogram();
    return out;
}catch(...){return {};}
static bool copyExif(IWICBitmapFrameEncode* enc,IWICImagingFactory* f,const Str& src){
    Mapping m(src);Com<IWICBitmapDecoder> dec;
    Com<IWICBitmapFrameDecode> b;Com<IWICMetadataQueryReader> q;Com<IWICMetadataQueryWriter> wr;
    if(!openWic(f,m,ext(src),dec)||FAILED(dec->GetFrame(0,&b))||FAILED(b->GetMetadataQueryReader(&q))||
       FAILED(enc->GetMetadataQueryWriter(&wr)))return false;
    for(auto n:{271,272,306,315,33432,33434,33437,34855,36867,37386,42036,1,2,3,4,5,6}){
        Str section=n<7?L"/gps":(n>=33434?L"/exif":L"");
        Str key=L"/app1/ifd"+section+tag(n);Value v(q.Get(),key);
        if(v.vt!=VT_EMPTY&&FAILED(wr->SetMetadataByName(key.c_str(),&v)))return false;
    }
    return true;
}
bool save(const Frame& im,const Str& src,const Str& dest,bool replace,bool keep)try{
    Str t=ext(dest);
    bool jpg=t==L"jpg"||t==L"jpeg";
    bool webp=t==L"webp";
    if((!jpg&&!webp&&t!=L"png")||!im.w||!im.h||!local(src)||!local(parent(dest),true)||!validName(name(dest))||
       dest.size()>=MAX_PATH|| (replace&&(src!=dest||!local(dest)))||(!replace&&GetFileAttributesW(dest.c_str())!=INVALID_FILE_ATTRIBUTES))return false;
    if(keep&&!jpg)return false;
    auto temp=join(parent(dest),L".lp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".tmp");
    bool ok=false;
    if(webp){
        uint8_t* encoded=nullptr;
        size_t encSize=WebPEncodeBGRA(reinterpret_cast<const uint8_t*>(im.px.data()),int(im.w),int(im.h),int(im.w*4),90.0f,&encoded);
        if(!encoded||!encSize||encSize>0x7FFFFFFFu){if(encoded)WebPFree(encoded);return false;}
        {
            Handle h(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            if(!h){WebPFree(encoded);return false;}
            DWORD written=0;
            ok=WriteFile(h.h,encoded,DWORD(encSize),&written,nullptr)&&written==DWORD(encSize)&&FlushFileBuffers(h.h);
        }
        WebPFree(encoded);
    }else{
        Com<IWICImagingFactory> f;Com<IStream> stream;Com<IWICBitmapEncoder> enc;Com<IWICBitmapFrameEncode> frame;
        if(!factory(f)||FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))||
           FAILED(f->CreateEncoder(jpg?GUID_ContainerFormatJpeg:GUID_ContainerFormatPng,nullptr,&enc))||
           FAILED(enc->Initialize(stream.Get(),WICBitmapEncoderNoCache))||FAILED(enc->CreateNewFrame(&frame,nullptr))||
           FAILED(frame->Initialize(nullptr))||FAILED(frame->SetSize(im.w,im.h)))return false;
        auto fmt=jpg?GUID_WICPixelFormat24bppBGR:GUID_WICPixelFormat32bppBGRA;
        auto expected=fmt;
        if(FAILED(frame->SetPixelFormat(&fmt))||fmt!=expected)return false;
        if(keep&&!copyExif(frame.Get(),f.Get(),src))return false;
        if(jpg){
            std::vector<BYTE> line(im.w*3);
            for(UINT y=0;y<im.h;y++){
                for(UINT x=0;x<im.w;x++){
                    auto c=im.px[y*im.w+x]; unsigned a=c>>24;
                    for(UINT k=0;k<3;k++)line[x*3+k]=BYTE((c&255)*a/255+255-a),c>>=8;
                }
                if(FAILED(frame->WritePixels(1,im.w*3,im.w*3,line.data())))return false;
            }
        }else if(FAILED(frame->WritePixels(im.h,im.w*4,im.w*im.h*4,(BYTE*)im.px.data())))return false;
        if(FAILED(frame->Commit())||FAILED(enc->Commit()))return false;
        HGLOBAL mem{};STATSTG stat{};
        if(FAILED(GetHGlobalFromStream(stream.Get(),&mem))||FAILED(stream->Stat(&stat,STATFLAG_NONAME))||stat.cbSize.HighPart)return false;
        {
            Handle h(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
            if(!h)return false;
            DWORD written=0; auto data=GlobalLock(mem);
            if(data){ok=WriteFile(h.h,data,stat.cbSize.LowPart,&written,nullptr)&&written==stat.cbSize.LowPart&&FlushFileBuffers(h.h);GlobalUnlock(mem);}
        }
    }
    if(ok&&local(temp)&&local(parent(dest),true)&&(!replace||local(dest))&&
       MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0)))return true;
    if(local(temp))DeleteFileW(temp.c_str());
    return false;
}catch(...){return false;}
}
