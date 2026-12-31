#include "image.h"
#include <webp/decode.h>
#include <lunasvg.h>
#include <libheif/heif.h>
#include <cstring>
#include <cmath>
#include <cctype>
namespace lp {
bool Frame::allocate(unsigned x,unsigned y){
    if(!x||!y||x>16384||y>16384||uint64_t(x)*y>pixelLimit)return false;
    w=x;h=y;px.assign(size_t(x)*y,0);return true;
}
void Frame::histogram(){
    hist.fill(0);
    uint32_t mask=0xffffffff;
    for(auto c:px){
        mask&=c;
        ++hist[((c&255)*19+((c>>8)&255)*183+((c>>16)&255)*54)>>8];
    }
    opaque=(mask>>24)==255;
}
static uint32_t rgba(unsigned r,unsigned g,unsigned b,unsigned a=255){
    return ((a&255)<<24)|((r&255)<<16)|((g&255)<<8)|(b&255);
}
using Byte=unsigned char;
static bool qoi(const Byte* d,size_t n,Frame& out){
    if(n<22||memcmp(d,"qoif",4)||d[4]||d[5]||d[8]||d[9]||(d[12]!=3&&d[12]!=4)||d[13]>1)return false;
    static const Byte end[8]={0,0,0,0,0,0,0,1};
    if(memcmp(d+n-8,end,8)||!out.allocate(d[6]*256+d[7],d[10]*256+d[11]))return false;
    size_t pos=14; n-=8;
    uint32_t table[64]{}, c=0xff000000;
    unsigned repeat=0;
    for(auto& v:out.px){
        if(repeat){--repeat;v=c;continue;}
        if(pos>=n)return false;
        unsigned op=d[pos++],r=(c>>16)&255,g=(c>>8)&255,b=c&255,a=c>>24;
        if(op>=254){
            if(n-pos<(op==255?4u:3u))return false;
            r=d[pos++];g=d[pos++];b=d[pos++];if(op==255)a=d[pos++];
        }else if(op<64){c=table[op];v=c;continue;}
        else if(op<128){r+=((op>>4)&3)-2;g+=((op>>2)&3)-2;b+=(op&3)-2;}
        else if(op<192){
            if(pos==n)return false;
            int dg=int(op&63)-32;
            auto t=d[pos++];r+=dg+(t>>4)-8;g+=dg;b+=dg+(t&15)-8;
        }else repeat=op&63;
        c=rgba(r,g,b,a);table[(r*3+g*5+b*7+a*11)&63]=c;v=c;
    }
    return !repeat&&pos==n;
}
static bool tga(const Byte* d,size_t n,Frame& out){
    if(n<18||d[1]||(d[17]&192))return false;
    auto type=d[2],bits=d[16];
    bool gray=type==3||type==11;
    if(gray?bits!=8:((type!=2&&type!=10)||(bits!=24&&bits!=32&&bits!=16)))return false;
    if(!out.allocate(d[12]+256*d[13],d[14]+256*d[15]))return false;
    size_t k=18+d[0], i=0;
    while(i<out.px.size()){
        if(k>=n)return false;
        unsigned header=type>=10?d[k++]:0,count=(header&127)+1;
        if(count>out.px.size()-i)return false;
        uint32_t c=0;
        for(unsigned j=0;j<count;j++,i++){
            if(!j||header<128){
                if(k+bits/8>n)return false;
                auto p=d+k;k+=bits/8;
                if(gray)c=rgba(*p,*p,*p);
                else if(bits==16){
                    int z=p[0]+p[1]*256;
                    c=rgba(((z>>10)&31)*255/31,((z>>5)&31)*255/31,(z&31)*255/31,!(d[17]&15)||(z&32768)?255:0);
                }else c=rgba(p[2],p[1],p[0],bits==32?p[3]:255);
            }
            auto x=i%out.w,y=i/out.w;
            if(d[17]&16)x=out.w-1-x;
            if(!(d[17]&32))y=out.h-1-y;
            out.px[y*out.w+x]=c;
        }
    }
    return true;
}
bool rawDecode(const Byte* data,size_t n,const Str& t,Frame& out,unsigned edge,DecodeControl control){
    if(t==L"qoi")return qoi(data,n,out);
    if(t==L"tga")return tga(data,n,out);
    int w=0,h=0;
    if(t!=L"webp"||!WebPGetInfo(data,n,&w,&h)||w<=0||h<=0||uint64_t(w)*h>100000000)return false;
    out.sourceW=w;out.sourceH=h;
    double fit=edge?double(edge)/std::max(w,h):1;
    if(control.screenW&&control.screenH)
        fit=std::min(double(control.screenW)/w,double(control.screenH)/h);
    if(fit>=1)
        return out.allocate(w,h)&&WebPDecodeBGRAInto(data,n,(Byte*)out.px.data(),out.px.size()*4,w*4);
    if(!out.allocate(std::max(1u,unsigned(w*fit)),std::max(1u,unsigned(h*fit))))return false;
    WebPDecoderConfig config{};
    if(!WebPInitDecoderConfig(&config))return false;
    config.options.use_scaling=1;
    config.options.scaled_width=out.w;config.options.scaled_height=out.h;
    config.output.colorspace=MODE_BGRA;
    config.output.is_external_memory=1;
    config.output.u.RGBA={reinterpret_cast<Byte*>(out.px.data()),int(out.w*4),out.px.size()*4};
    auto result=WebPDecode(data,n,&config);
    WebPFreeDecBuffer(&config.output);
    return result==VP8_STATUS_OK;
}
static bool hasTokenCI(const Byte* d,size_t n,const char* tok){
    size_t len=strlen(tok);
    if(n<len)return false;
    for(size_t i=0;i+len<=n;i++){
        size_t j=0;
        while(j<len&&tolower((unsigned char)d[i+j])==tok[j])++j;
        if(j==len)return true;
    }
    return false;
}
bool svgDecode(const Byte* data,size_t n,unsigned edge,bool dimensionsOnly,Frame& out){
    // Offline-only SVG rasterizer: reject XML entity expansion / huge payloads.
    if(!data||n<10||n>32u*1024u*1024u)return false;
    size_t head=std::min<size_t>(n,4096);
    if(!hasTokenCI(data,head,"<svg"))return false;
    if(hasTokenCI(data,n,"<!entity"))return false;
    auto doc=lunasvg::Document::loadFromData(reinterpret_cast<const char*>(data),n);
    if(!doc)return false;
    double nw=doc->width(),nh=doc->height();
    if(!(nw>0.0)||!(nh>0.0)||!std::isfinite(nw)||!std::isfinite(nh))return false;
    unsigned srcW=std::clamp<unsigned>(static_cast<unsigned>(std::lround(nw)),1,16384);
    unsigned srcH=std::clamp<unsigned>(static_cast<unsigned>(std::lround(nh)),1,16384);
    out.sourceW=srcW;out.sourceH=srcH;out.count=1;
    if(dimensionsOnly){out.w=srcW;out.h=srcH;return true;}
    unsigned tw=srcW,th=srcH;
    unsigned targetMax=edge?edge:std::clamp<unsigned>(std::max(srcW,srcH),1024,4096);
    if(edge||std::max(srcW,srcH)>targetMax||std::max(srcW,srcH)<1024){
        double k=double(targetMax)/std::max(double(srcW),double(srcH));
        tw=std::max(1u,static_cast<unsigned>(std::lround(srcW*k)));
        th=std::max(1u,static_cast<unsigned>(std::lround(srcH*k)));
    }
    if(!out.allocate(tw,th))return false;
    auto bmp=doc->renderToBitmap(int(tw),int(th));
    if(bmp.isNull())return false;
    const Byte* src=bmp.data();
    int stride=bmp.stride();
    // lunasvg/plutovg produces premultiplied ARGB32 (BGRA byte order on little-endian);
    // unpremultiply to straight BGRA32 expected by Local Photos.
    for(unsigned y=0;y<th;y++){
        const Byte* row=src+size_t(y)*stride;
        for(unsigned x=0;x<tw;x++){
            unsigned b=row[x*4+0],g=row[x*4+1],r=row[x*4+2],a=row[x*4+3];
            if(a>0&&a<255){
                r=std::min(255u,(r*255u+a/2)/a);
                g=std::min(255u,(g*255u+a/2)/a);
                b=std::min(255u,(b*255u+a/2)/a);
            }
            out.px[size_t(y)*tw+x]=rgba(r,g,b,a);
        }
    }
    return true;
}
bool heifDecode(const Byte* data,size_t n,unsigned index,bool dimensionsOnly,Frame& out){
    if(!data||n<16)return false;
    heif_context* ctx=heif_context_alloc();
    if(!ctx)return false;
    struct Guard {
        heif_context* c=nullptr;
        heif_image_handle* h=nullptr;
        heif_image* im=nullptr;
        ~Guard(){
            if(im)heif_image_release(im);
            if(h)heif_image_handle_release(h);
            if(c)heif_context_free(c);
        }
    } g{ctx};
    auto err=heif_context_read_from_memory_without_copy(ctx,data,n,nullptr);
    if(err.code!=heif_error_Ok)return false;
    int total=heif_context_get_number_of_top_level_images(ctx);
    if(total<=0||index>=unsigned(total))return false;
    out.count=unsigned(total);
    heif_item_id id=0;
    if(index==0){
        err=heif_context_get_primary_image_handle(ctx,&g.h);
        if(err.code!=heif_error_Ok)return false;
    }else{
        std::vector<heif_item_id> ids;
        ids.resize(static_cast<size_t>(total));
        int got=heif_context_get_list_of_top_level_image_IDs(ctx,ids.data(),total);
        if(got<=int(index))return false;
        id=ids[index];
        err=heif_context_get_image_handle(ctx,id,&g.h);
        if(err.code!=heif_error_Ok)return false;
    }
    int w=heif_image_handle_get_width(g.h),h=heif_image_handle_get_height(g.h);
    if(w<=0||h<=0||unsigned(w)>16384||unsigned(h)>16384||uint64_t(w)*h>out.pixelLimit)return false;
    out.sourceW=unsigned(w);out.sourceH=unsigned(h);
    if(dimensionsOnly){out.w=unsigned(w);out.h=unsigned(h);return true;}
    heif_decoding_options* opts=heif_decoding_options_alloc();
    if(opts){
        opts->convert_hdr_to_8bit=1;
        opts->ignore_transformations=0;
    }
    err=heif_decode_image(g.h,&g.im,heif_colorspace_RGB,heif_chroma_interleaved_RGBA,opts);
    if(opts)heif_decoding_options_free(opts);
    if(err.code!=heif_error_Ok||!g.im)return false;
    int iw=heif_image_get_width(g.im,heif_channel_interleaved);
    int ih=heif_image_get_height(g.im,heif_channel_interleaved);
    int stride=0;
    const uint8_t* plane=heif_image_get_plane_readonly(g.im,heif_channel_interleaved,&stride);
    if(!plane||iw<=0||ih<=0||!out.allocate(unsigned(iw),unsigned(ih)))return false;
    out.sourceW=unsigned(iw);out.sourceH=unsigned(ih);
    for(unsigned y=0;y<out.h;y++){
        const uint8_t* row=plane+size_t(y)*stride;
        for(unsigned x=0;x<out.w;x++){
            out.px[size_t(y)*out.w+x]=rgba(row[x*4+0],row[x*4+1],row[x*4+2],row[x*4+3]);
        }
    }
    return true;
}
}
