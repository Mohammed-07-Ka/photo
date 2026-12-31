#pragma once
#include "local.h"
#include <array>
#include <atomic>
namespace lp {
inline constexpr unsigned neighborPixels=36u*1024*1024/4;
struct DecodeControl {
    const std::atomic_uint* epoch=nullptr;
    unsigned token=0;
    bool speculative=false;
    UINT screenW=0,screenH=0;
    bool cancelled()const{return epoch&&*epoch!=token;}
};
struct Frame {
    unsigned pixelLimit=100000000;
    unsigned w=0,h=0,count=1,delay=100,sourceW=0,sourceH=0;
    std::vector<uint32_t> px;
    std::array<unsigned,256> hist{};
    Str info, gps;
    bool gif=false,opaque=false,reduced=false;
    UINT gifIndex=0,disposal=0,left=0,top=0,frameW=0,frameH=0;
    uint64_t modified=0;
    std::vector<uint32_t> restore;
    bool allocate(unsigned x,unsigned y);
    void histogram();
};
using Picture=std::shared_ptr<Frame>;
bool isRawExt(const Str& t);
Picture decode(const Str& path,unsigned index=0,unsigned maxEdge=0,bool dimensionsOnly=false,Picture previous={},DecodeControl control={});
bool jpeg(const Str& type);
bool save(const Frame& image,const Str& source,const Str& dest,bool replace,bool keepExif,uint64_t expectedModified=0);
bool rawDecode(const unsigned char* data,size_t size,const Str& type,Frame& out,unsigned edge=0,DecodeControl control={});
bool svgDecode(const unsigned char* data,size_t size,unsigned edge,bool dimensionsOnly,Frame& out);
bool heifDecode(const unsigned char* data,size_t size,unsigned index,bool dimensionsOnly,Frame& out);
}
