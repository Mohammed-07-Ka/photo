#pragma once
#include "local.h"
#include <array>
namespace lp {
struct Frame {
    unsigned w=0,h=0,count=1,delay=100,sourceW=0,sourceH=0;
    std::vector<uint32_t> px;
    std::array<unsigned,256> hist{};
    Str info, gps;
    bool gif=false,opaque=false;
    bool allocate(unsigned x,unsigned y);
    void histogram();
};
using Picture=std::shared_ptr<Frame>;
Picture decode(const Str& path,unsigned index=0,unsigned maxEdge=0,bool dimensionsOnly=false);
bool save(const Frame& image,const Str& source,const Str& dest,bool replace,bool keepExif);
bool rawDecode(const unsigned char* data,size_t size, const Str& type,Frame& out);
}
