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
    bool systemDark=v.dark;
    v.command(Theme);if(v.dark==systemDark)return 70;
    v.command(Theme);if(v.dark!=systemDark||!v.theme)return 71;
    v.command(FollowSystem);if(v.theme||v.dark!=systemDark)return 72;
    // Exercise the same asynchronous callbacks as navigation, with a synthetic file.
    wchar_t exe[MAX_PATH]{};
    if(!GetModuleFileNameW(nullptr,exe,MAX_PATH))return 76;
    Str fixture=Str(exe)+std::to_wstring(GetCurrentProcessId())+L".png";
    Frame fullImage;
    if(!fullImage.allocate(640,360))return 77;
    std::fill(fullImage.px.begin(),fullImage.px.end(),0xff3294c2);
    if(!save(fullImage,exe,fixture,false,false))return 78;
    struct Cleanup{Str path;~Cleanup(){DeleteFileW(path.c_str());}} cleanup{fixture};
    v.path=fixture;
    v.photo=decode(fixture,0,0,false,{},{nullptr,0,false,320,180});
    if(!v.photo||!v.photo->reduced||!v.gpu.resize(640,480))return 79;
    v.refresh=true;v.paint();
    auto finish=[&]{
        if(!v.busy||v.primary.tasks.size()!=1)return false;
        auto work=std::move(v.primary.tasks.front());v.primary.tasks.pop_front();
        auto done=work();done();v.paint();
        return !v.busy&&v.photo&&!v.photo->reduced&&v.photo->px==fullImage.px;
    };
    v.command(Actual);
    if(!finish()||width(v.image)!=640||height(v.image)!=360)return 80;
    v.command(Fit);v.paint();
    if(!v.photo->reduced||v.fitPhoto)return 81;
    v.command(ToggleEdit);
    if(!finish()||v.panel!=2)return 82;
    v.command(CancelEdit);v.paint();
    if(!v.photo->reduced||v.panel||v.fitPhoto)return 83;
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
    // Keep both arrows available in the viewer so hiding them in edit mode is tested.
    v.files={{L"one.png"},{L"sample.png"},{L"three.png"}};v.index=1;
    for(auto& file:v.files)v.thumbs[file.path]=v.photo;
    // The test viewer has no worker threads. Inspect the queued neighbors before dispatch.
    v.prefetch();v.prefetch();
    if(v.secondary.tasks.size()!=2)return 73;
    v.secondary.cancel();
    if(!v.secondary.tasks.empty())return 74;
    auto current=std::move(v.photo);
    v.busy=true;v.paint();
    if(v.photo||!v.busy)return 75;
    v.photo=std::move(current);v.busy=false;v.refresh=true;
    auto verify=[&]{
        if(!v.gpu.preview||v.hits.empty())return false;
        for(auto& a:v.hits){
            auto r=a.box;
            if(r.top<0||r.left<0||r.right>v.gpu.w+.1f||r.bottom>v.gpu.h+.1f||width(r)<=0||height(r)<=0)return false;
            if(v.panel==2&&(a.id>=Thumb||a.id==Prev||a.id==Next||a.id==Strip))return false;
            for(auto& b:v.hits){
                if(&a==&b)continue;
                if(std::min(r.right,b.box.right)>std::max(r.left,b.box.left)+.1f&&
                   std::min(r.bottom,b.box.bottom)>std::max(r.top,b.box.top)+.1f)return false;
            }
        }
        return true;
    };
    // Synthetic releases exercise the real hit list without starting the updater.
    using update::State;
    v.updater.release.tag=L"v1.2.3";
    for(bool rtl:{false,true}){
        v.dpi=1.5f;v.ar=rtl;v.palette();
        if(!v.gpu.resize(831,705))return 84;
        for(auto state:{State::Available,State::Downloading,State::Verifying,State::VerifyError,State::Ready}){
            v.updater.state=state;v.paint();
            if(!verify()||v.stage.top!=96*v.dpi)return 85;
            bool progress=state==State::Downloading||state==State::Verifying;
            int buttons=0;
            for(auto& hit:v.hits)if(hit.id==UpdateNow||hit.id==UpdateLater){
                if(hit.box.top<52*v.dpi||hit.box.bottom>v.stage.top)return 86;
                if((hit.box.left>v.gpu.w/2)==rtl)return 87;
                ++buttons;
            }
            if(buttons!=(progress?0:2))return 88;
        }
        v.command(ToggleEdit);v.paint();
        if(!verify()||v.stage.top!=52*v.dpi||!v.cropping())return 89;
        v.command(ToggleEdit);v.updater.state=State::Hidden;v.paint();
        if(!verify()||v.stage.top!=52*v.dpi)return 90;
    }
    for(float dpi:{1.f,1.5f,2.f}){
        v.dpi=dpi;v.ar=dpi==1.5f;v.palette();
        if(!v.gpu.resize(UINT(710*dpi),UINT(502*dpi)))return 26;
        v.paint();if(!verify())return 27;
        v.command(ToggleEdit);
        for(int id=TabCrop;id<=TabMarkup;id++){
            v.command(id);v.paint();if(!verify())return 28;
            if(id==TabFilter)for(auto& card:v.cards)if(!card)return 29;
        }
        v.command(Swatch+3);v.command(Tool+1);
        Point a{v.image.left+32,v.image.top+32};
        v.mouseDown(a);v.mouseUp({a.x+12,a.y+12});
        if(v.edit.marks.size()!=1||v.edit.marks[0].color!=penColors[3])return 30;
        v.command(Undo);v.command(TabCrop);v.paint();
        for(int i:{1,2,4,8,5,6,9,10}){
            Rect r=v.cropRect();
            float x=i&1?r.left:i&2?r.right:(r.left+r.right)/2;
            float y=i&4?r.top:i&8?r.bottom:(r.top+r.bottom)/2;
            if(v.grip({x,y})!=i)return 31;
            v.mouseDown({x,y});
            v.mouseUp({x+(i&1?20.f:-20.f),y+(i&4?20.f:-20.f)});
            if(!v.changed()||width(v.cropRect())<=0||height(v.cropRect())<=0)return 32;
            v.command(Undo);
        }
        v.command(Rotate);v.command(FlipX);v.paint();v.command(Ratio+4);
        Rect crop=v.cropRect();if(fabsf(width(crop)/height(crop)-4.f/3)>.001f)return 33;
        v.command(TabAdjust);v.paint();
        auto s=v.gpu.preview->GetPixelSize();
        if(s.width!=540||s.height!=405)return 34;
        v.command(Compare);v.paint();
        if(v.gpu.preview->GetPixelSize().width!=960)return 35;
        v.command(Undo);v.command(Undo);v.command(Undo);v.command(ToggleEdit);
        if(v.changed()||v.compare||v.panel)return 36;
    }
    v.command(ToggleEdit);v.command(TabFilter);v.paint();
    int tiles=0;
    for(auto& hit:v.hits)if(hit.id>=Filter&&hit.id<Filter+8)++tiles;
    if(tiles!=8||!verify())return 37;
    // Test tones include neutral gray, black, white and a blue midtone.
    for(unsigned i=0;i<v.photo->px.size();++i){
        constexpr unsigned colors[]={0xff808080,0xff000000,0xffffffff,0xff4060b0};
        v.photo->px[i]=colors[(i%960)/240];
    }
    v.gpu.clear();v.cards={};v.refresh=true;v.paint();
    auto matches=[&](const Picture& expected){
        auto actual=v.gpu.readback();return actual&&actual->px==expected->px;
    };
    std::set<unsigned> outputs;
    for(int i=0;i<8;i++){
        v.command(Filter+i);v.paint();
        auto im=v.gpu.readback();if(!im)return 38;
        unsigned gray=im->px[100],black=im->px[300]&255,white=im->px[600]&255;
        if(!outputs.insert(im->px[850]).second)return 39;
        if(!i&&im->px!=v.photo->px)return 40;
        if(i==5&&!(((gray>>16)&255)>((gray>>8)&255)&&((gray>>8)&255)>(gray&255)))return 41;
        if(i==6&&(!black||white>=255||((gray>>16)&255)<=(gray&255)))return 42;
        if(i==7&&(!black||white>=255))return 43;
        if(i>=5){
            v.command(Undo);v.paint();
            auto previous=v.gpu.readback();if(!previous||previous->px==im->px)return 44;
            v.command(Redo);v.paint();
            if(!matches(im))return 45;
            v.command(Compare);v.paint();
            if(!matches(v.photo))return 46;
            v.command(Compare);v.command(Reset);v.paint();
            if(!matches(v.photo))return 47;
            v.command(Undo);
        }
    }
    return 0;
}
