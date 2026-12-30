#include "viewer.h"
#include <cstdio>
using namespace lp;
int smoke(HWND hwnd,bool warp){
    Renderer r;
    if(!r.init(hwnd,warp))return 11;
    if(!warp){
        Ptr<IDXGIDevice> d;Ptr<IDXGIAdapter> a;DXGI_ADAPTER_DESC desc{};
        if(FAILED(r.device.As(&d))||FAILED(d->GetAdapter(&a))||FAILED(a->GetDesc(&desc))||desc.VendorId!=0x8086)return 16;
    }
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

int viewerTest(Viewer& v){
    v.dpi=1.5f;v.palette();
    v.photo=std::make_shared<Frame>();
    v.photo->allocate(960,540);
    std::fill(v.photo->px.begin(),v.photo->px.end(),0xff0060aa);
    v.photo->histogram();
    v.files={{L"sample.png"}};v.path=v.files[0].path;
    v.thumbs[v.path]=v.photo;
    if(!v.gpu.resize(1740,900))return 20;
    for(bool rtl:{false,true}){
        v.ar=rtl;v.palette();v.refresh=true;v.paint();
        if(!v.gpu.preview||v.hits.empty())return 21;
        v.key('1');v.paint();
        if(width(v.image)!=960||height(v.image)!=540)return 22;
        v.command(ToggleEdit);v.paint();
        for(auto& hit:v.hits)if(hit.box.bottom>v.gpu.h||hit.box.left<0||hit.box.right>v.gpu.w)return 23;
        v.command(Rotate);v.paint();
        auto result=v.gpu.readback();
        if(!result||result->w!=540||result->h!=960)return 24;
        v.command(Undo);v.command(Redo);v.command(Undo);v.paint();
        if(v.changed()||v.edit.angle)return 25;
        v.command(Info);v.paint();v.command(Info);
    }
    return 0;
}
