#include "render.h"
#include <cstdio>
using namespace lp;
int smoke(HWND hwnd,bool warp){
    Renderer r;
    if(!r.init(hwnd,warp))return 11;
    auto f=std::make_shared<Frame>();
    f->allocate(40,20);
    std::fill(f->px.begin(),f->px.end(),0xff336699);
    Edit e;e.angle=1;
    if(!r.process(f,e))return 12;
    auto a=r.readback();
    if(!a||a->w!=20||a->h!=40||a->px[0]!=0xff336699)return 13;
    e.values[0]=.5f;
    if(!r.process(f,e))return 14;
    a=r.readback();
    if(!a||a->px[0]==0xff336699)return 15;
    r.trim();
    return 0;
}
