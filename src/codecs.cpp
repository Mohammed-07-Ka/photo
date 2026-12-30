#include "image.h"
#include <webp/decode.h>
#include <cstring>
namespace lp {
bool Frame::allocate(unsigned x,unsigned y){
    if(!x||!y||x>16384||y>16384||uint64_t(x)*y>100000000)return false;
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
bool rawDecode(const Byte* data,size_t n,const Str& t,Frame& out){
    if(t==L"qoi")return qoi(data,n,out);
    if(t==L"tga")return tga(data,n,out);
    int w=0,h=0;
    return t==L"webp"&&WebPGetInfo(data,n,&w,&h)&&out.allocate(w,h)&&
        WebPDecodeBGRAInto(data,n,(Byte*)out.px.data(),out.px.size()*4,w*4);
}
}
