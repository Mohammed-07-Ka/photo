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
    if(jpeg(t))cls=&CLSID_WICJpegDecoder;
    if(t==L"png")cls=&CLSID_WICPngDecoder;
    if(t==L"gif")cls=&CLSID_WICGifDecoder;
    if(t==L"bmp"||t==L"dib"||t==L"rle")cls=&CLSID_WICBmpDecoder;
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
static bool pixels(IWICImagingFactory* f,Com<IWICBitmapSource> b,Frame& out,UINT edge,DecodeControl control={}){
    UINT w=0,h=0;
    if(FAILED(b->GetSize(&w,&h))||!w||!h||uint64_t(w)*h>100000000)return false;
    out.sourceW=w;out.sourceH=h;
    if(control.screenW&&control.screenH){
        double fit=std::min(double(control.screenW)/w,double(control.screenH)/h);
        if(fit<1)edge=std::max(1u,UINT(std::ceil(std::max(w,h)*fit)));
    }
    if(edge&&std::max(w,h)>edge){
        double k=double(edge)/std::max(w,h);
        w=std::max(1u,UINT(w*k));h=std::max(1u,UINT(h*k));
        Com<IWICBitmapScaler> scaled;
        if(FAILED(f->CreateBitmapScaler(&scaled))||FAILED(scaled->Initialize(b.Get(),w,h,WICBitmapInterpolationModeLinear)))return false;
        b=scaled;
    }
    if(control.cancelled()||!out.allocate(w,h))return false;
    GUID format{};
    if(FAILED(b->GetPixelFormat(&format)))return false;
    if(format!=GUID_WICPixelFormat32bppBGRA){
        Com<IWICFormatConverter> cv;
        if(FAILED(f->CreateFormatConverter(&cv))||
           FAILED(cv->Initialize(b.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
        b=cv;
    }
    // Write directly into the final frame. Check the navigation token between WIC strips.
    for(UINT y=0;y<h;){
        UINT rows=control.epoch&&!edge?std::min(256u,h-y):h;
        WICRect rect{0,INT(y),INT(w),INT(rows)};
        if(control.cancelled()||FAILED(b->CopyPixels(&rect,w*4,w*rows*4,(BYTE*)(out.px.data()+w*y))))return false;
        y+=rows;
    }
    return true;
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
Picture decode(const Str& path,unsigned index,unsigned edge,bool dimensionsOnly,Picture previous,DecodeControl control)try{
    if(control.cancelled()||!supported(path))return {};
    Mapping m(path);if(!m.data)return {};
    auto t=ext(path);auto out=std::make_shared<Frame>();Com<IWICImagingFactory> f;
    if(control.speculative){
        if(t==L"gif")return {};
        out->pixelLimit=neighborPixels;
    }
    if(!factory(f))return {};
    const bool display=control.screenW&&control.screenH;
    if(display&&t!=L"gif"&&t!=L"svg")edge=std::max(control.screenW,control.screenH);
    if(t==L"svg"){
        if(!svgDecode(m.data,m.size,edge,dimensionsOnly,*out))return {};
    }else if(t==L"webp"||t==L"qoi"||t==L"tga"){
        if(!rawDecode(m.data,m.size,t,*out,edge,control))return {};
        if(!out->sourceW){out->sourceW=out->w;out->sourceH=out->h;}
        if(edge&&std::max(out->w,out->h)>edge){
            Com<IWICBitmap> src;
            if(FAILED(f->CreateBitmapFromMemory(out->w,out->h,GUID_WICPixelFormat32bppBGRA,out->w*4,out->w*out->h*4,(BYTE*)out->px.data(),&src)))return {};
            auto thumbnail=std::make_shared<Frame>();
            if(!pixels(f.Get(),src,*thumbnail,edge,control))return {};
            out=thumbnail;
        }
    }else if((t==L"heic"||t==L"heif"||t==L"avif")&&heifDecode(m.data,m.size,index,dimensionsOnly,*out)){

        if(edge&&!dimensionsOnly&&std::max(out->w,out->h)>edge){
            Com<IWICBitmap> src;
            if(FAILED(f->CreateBitmapFromMemory(out->w,out->h,GUID_WICPixelFormat32bppBGRA,out->w*4,out->w*out->h*4,(BYTE*)out->px.data(),&src)))return {};
            auto thumbnail=std::make_shared<Frame>();
            if(!pixels(f.Get(),src,*thumbnail,edge,control))return {};
            thumbnail->count=out->count;
            out=thumbnail;
        }
    }else{
        Com<IWICBitmapDecoder> d;
        if(!openWic(f.Get(),m,t,d)||FAILED(d->GetFrameCount(&out->count))||index>=out->count||out->count>65535)return {};
        if(control.speculative&&out->count!=1)return {};
        if(t==L"gif"&&!edge&&!dimensionsOnly){
            out->modified=modifiedTime(m.h.h);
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
            if((display||!edge)&&!dimensionsOnly)metadata(*out,q.Get(),root);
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
            if(!pixels(f.Get(),src,*out,edge,control))return {};
        }
    }
    if(control.cancelled())return {};
    out->modified=modifiedTime(m.h.h);
    out->reduced=display&&t!=L"svg"&&(out->w!=out->sourceW||out->h!=out->sourceH);
    if((!edge||display)&&!dimensionsOnly)out->histogram();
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
static bool writeBytes(HANDLE file,const void* data,DWORD size){
    DWORD n=0;
    return WriteFile(file,data,size,&n,nullptr)&&n==size;
}
static bool writeQoi(HANDLE file,const Frame& im){
    BYTE header[]={'q','o','i','f',BYTE(im.w>>24),BYTE(im.w>>16),BYTE(im.w>>8),BYTE(im.w),
        BYTE(im.h>>24),BYTE(im.h>>16),BYTE(im.h>>8),BYTE(im.h),4,0};
    if(!writeBytes(file,header,sizeof header))return false;
    // RGB, RGBA and runs suffice for an exact stream. Bound scratch space to one row.
    std::vector<BYTE> row(im.w*5);
    uint32_t prev=0xff000000;
    for(UINT y=0;y<im.h;y++){
        DWORD n=0;
        auto line=im.px.data()+y*im.w;
        for(UINT x=0;x<im.w;){
            auto c=line[x++];
            if(c==prev){
                UINT run=1;
                while(x<im.w&&line[x]==c&&run<62){++run;++x;}
                row[n++]=BYTE(0xc0|(run-1));continue;
            }
            bool alpha=(prev>>24)!=(c>>24);
            row[n++]=alpha?255:254;
            row[n++]=BYTE(c>>16);row[n++]=BYTE(c>>8);row[n++]=BYTE(c);
            if(alpha)row[n++]=BYTE(c>>24);
            prev=c;
        }
        if(!writeBytes(file,row.data(),n))return false;
    }
    BYTE end[8]={0,0,0,0,0,0,0,1};
    return writeBytes(file,end,sizeof end);
}
bool jpeg(const Str& t){return t==L"jpg"||t==L"jpeg"||t==L"jfif"||t==L"jpe";}
static bool encode(HANDLE file,const Frame& im,const Str& src,const Str& t,bool keep){
    if(t==L"qoi")return writeQoi(file,im);
    if(t==L"tga"){
        if(im.w>65535||im.h>65535)return false;
        BYTE header[18]={0,0,2,0,0,0,0,0,0,0,0,0,BYTE(im.w),BYTE(im.w>>8),BYTE(im.h),BYTE(im.h>>8),32,0x28};
        return writeBytes(file,header,sizeof header)&&writeBytes(file,im.px.data(),im.w*im.h*4);
    }
    if(t==L"webp"){
        uint8_t* encoded=nullptr;
        size_t size=WebPEncodeBGRA((const uint8_t*)im.px.data(),im.w,im.h,im.w*4,90.f,&encoded);
        bool ok=encoded&&size&&size<=0x7fffffff&&writeBytes(file,encoded,DWORD(size));
        WebPFree(encoded);return ok;
    }
    bool icon=t==L"ico",wmp=t==L"jxr"||t==L"wdp"||t==L"hdp";
    const GUID* container=nullptr;
    if(jpeg(t))container=&GUID_ContainerFormatJpeg;
    else if(icon||t==L"png")container=&GUID_ContainerFormatPng;
    else if(t==L"bmp")container=&GUID_ContainerFormatBmp;
    else if(t==L"tif"||t==L"tiff")container=&GUID_ContainerFormatTiff;
    else if(wmp)container=&GUID_ContainerFormatWmp;
    if(!container)return false;
    Com<IWICImagingFactory> f;Com<IStream> stream;Com<IWICBitmapEncoder> enc;Com<IWICBitmapFrameEncode> frame;
    if(!factory(f)||FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))||
       FAILED(f->CreateEncoder(*container,&GUID_VendorMicrosoft,&enc))||
       FAILED(enc->Initialize(stream.Get(),WICBitmapEncoderNoCache))||FAILED(enc->CreateNewFrame(&frame,nullptr))||
       FAILED(frame->Initialize(nullptr))||FAILED(frame->SetSize(im.w,im.h)))return false;
    bool flatten=jpeg(t)||t==L"bmp"||wmp;
    auto fmt=flatten?GUID_WICPixelFormat24bppBGR:GUID_WICPixelFormat32bppBGRA;
    auto expected=fmt;
    if(FAILED(frame->SetPixelFormat(&fmt))||fmt!=expected)return false;
    if(keep&&!copyExif(frame.Get(),f.Get(),src))return false;
    if(flatten){
        std::vector<BYTE> line(im.w*3);
        for(UINT y=0;y<im.h;y++){
            for(UINT x=0;x<im.w;x++){
                auto c=im.px[y*im.w+x];unsigned a=c>>24;
                for(UINT k=0;k<3;k++)line[x*3+k]=BYTE((c&255)*a/255+255-a),c>>=8;
            }
            if(FAILED(frame->WritePixels(1,im.w*3,im.w*3,line.data())))return false;
        }
    }else if(FAILED(frame->WritePixels(im.h,im.w*4,im.w*im.h*4,(BYTE*)im.px.data())))return false;
    if(FAILED(frame->Commit())||FAILED(enc->Commit()))return false;
    HGLOBAL mem{};STATSTG stat{};
    if(FAILED(GetHGlobalFromStream(stream.Get(),&mem))||FAILED(stream->Stat(&stat,STATFLAG_NONAME))||stat.cbSize.HighPart)return false;
    DWORD size=stat.cbSize.LowPart;
    if(icon){
        BYTE entry[22]={0,0,1,0,1,0,BYTE(im.w),BYTE(im.h),0,0,1,0,32,0,
            BYTE(size),BYTE(size>>8),BYTE(size>>16),BYTE(size>>24),22,0,0,0};
        if(!writeBytes(file,entry,sizeof entry))return false;
    }
    auto data=GlobalLock(mem);if(!data)return false;
    bool ok=writeBytes(file,data,size);GlobalUnlock(mem);return ok;
}
bool save(const Frame& im,const Str& src,const Str& dest,bool replace,bool keep,uint64_t expectedModified)try{
    Str t=ext(dest);
    if(!im.w||!im.h||uint64_t(im.w)*im.h>100000000||im.px.size()!=size_t(im.w)*im.h||
       !local(src)||!local(parent(dest),true)||!validName(name(dest))||dest.size()>=MAX_PATH||
       (replace?src!=dest:GetFileAttributesW(dest.c_str())!=INVALID_FILE_ATTRIBUTES)||
       (keep&&(!jpeg(t)||!jpeg(ext(src)))))return false;
    if(t==L"ico"&&std::max(im.w,im.h)>256){
        Com<IWICImagingFactory> f;Com<IWICBitmap> b;Frame iconFrame;
        return factory(f)&&SUCCEEDED(f->CreateBitmapFromMemory(im.w,im.h,GUID_WICPixelFormat32bppBGRA,
               im.w*4,im.w*im.h*4,(BYTE*)im.px.data(),&b))&&pixels(f.Get(),b,iconFrame,256)&&save(iconFrame,src,dest,replace,false,expectedModified);
    }
    auto temp=join(parent(dest),L".lp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".tmp."+t);
    struct Cleanup{
        const Str& path;bool owned=false;
        ~Cleanup(){if(owned&&local(path))DeleteFileW(path.c_str());}
    } cleanup{temp};
    {
        Handle h(CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(!h)return false;
        cleanup.owned=true;
        if(!encode(h.h,im,src,t,keep)||!FlushFileBuffers(h.h))return false;
    }
    auto check=decode(temp);
    if(!check||check->w!=im.w||check->h!=im.h||!local(parent(dest),true)||!local(src))return false;
    if(expectedModified&&!unchanged(src,expectedModified))return false;
    if(!MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0)))return false;
    cleanup.owned=false;
    return true;
}catch(...){return false;}
}
