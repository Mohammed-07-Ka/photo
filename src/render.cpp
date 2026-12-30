#include "render.h"
#include "shaders.h"
namespace lp {
#define TRY(expr) do{if(FAILED(expr))return false;}while(false)
SIZE Edit::size(const Frame& im)const{
    LONG a=std::max(1L,std::lround(im.w*(crop.right-crop.left))),b=std::max(1L,std::lround(im.h*(crop.bottom-crop.top)));
    if(angle%2)std::swap(a,b);
    return width&&height?SIZE{LONG(width),LONG(height)}:SIZE{a,b};
}
bool Renderer::init(HWND hwnd,bool software){
    UINT flags=D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL feature{};
    auto create=[&](D3D_DRIVER_TYPE kind){
        return D3D11CreateDevice(nullptr,kind,nullptr,flags,nullptr,0,D3D11_SDK_VERSION,
            device.ReleaseAndGetAddressOf(),&feature,ctx.ReleaseAndGetAddressOf());
    };
    if(software||FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))TRY(create(D3D_DRIVER_TYPE_WARP));
    Ptr<IDXGIDevice1> dx;
    TRY(device.As(&dx));dx->SetMaximumFrameLatency(1);
    Ptr<IDXGIAdapter> adapter;TRY(dx->GetAdapter(&adapter));
    Ptr<IDXGIFactory2> factory;TRY(adapter->GetParent(IID_PPV_ARGS(&factory)));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferCount=2;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    TRY(factory->CreateSwapChainForHwnd(device.Get(),hwnd,&desc,nullptr,nullptr,&swap));
    factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
    Ptr<ID2D1Factory1> d;TRY(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d.GetAddressOf()));
    Ptr<ID2D1Device> dd;TRY(d->CreateDevice(dx.Get(),&dd));TRY(dd->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&dc));
    TRY(dc->CreateSolidColorBrush(D2D1::ColorF(0u),&brush));
    TRY(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(dw.GetAddressOf())));
    TRY(device->CreateVertexShader(vsCode,sizeof vsCode,nullptr,&vs));
    TRY(device->CreatePixelShader(psCode,sizeof psCode,nullptr,&ps));
    D3D11_SAMPLER_DESC sm{};sm.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sm.AddressU=sm.AddressV=sm.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sm.MaxLOD=D3D11_FLOAT32_MAX;sm.ComparisonFunc=D3D11_COMPARISON_NEVER;
    TRY(device->CreateSamplerState(&sm,&sampler));
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=80;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    TRY(device->CreateBuffer(&bd,nullptr,&constants));
    RECT r{};GetClientRect(hwnd,&r);return resize(r.right,r.bottom);
}
static HRESULT bitmap(ID2D1DeviceContext* dc,IDXGISurface* surf,bool screen,ID2D1Bitmap1** bm){
    auto props=D2D1::BitmapProperties1(screen?D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW:D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,screen?D2D1_ALPHA_MODE_IGNORE:D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
    return dc->CreateBitmapFromDxgiSurface(surf,&props,bm);
}
bool Renderer::resize(UINT x,UINT y){
    if(!x||!y||!dc)return false;
    dc->SetTarget(nullptr);screen.Reset();
    TRY(swap->ResizeBuffers(0,x,y,DXGI_FORMAT_UNKNOWN,0));
    Ptr<IDXGISurface> s;TRY(swap->GetBuffer(0,IID_PPV_ARGS(&s)));
    TRY(bitmap(dc.Get(),s.Get(),true,&screen));dc->SetTarget(screen.Get());w=x;h=y;
    return true;
}
void Renderer::clear(){
    current.reset();preview.Reset();source.Reset();output.Reset();view.Reset();
}
void Renderer::trim(){
    clear();Ptr<IDXGIDevice3> d;
    if(device&&SUCCEEDED(device.As(&d)))d->Trim();
}
bool Renderer::process(Picture im,const Edit& e){
    if(!im||!dc)return false;
    SIZE sz=e.size(*im);
    if(sz.cx>16384||sz.cy>16384||int64_t(sz.cx)*sz.cy>100000000)return false;
    D3D11_TEXTURE2D_DESC t{};t.Width=im->w;t.Height=im->h;t.MipLevels=t.ArraySize=t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_B8G8R8A8_UNORM;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    if(current!=im||!source){
        source.Reset();current.reset();
        Ptr<ID3D11Texture2D> tex;D3D11_SUBRESOURCE_DATA data{im->px.data(),im->w*4,0};
        TRY(device->CreateTexture2D(&t,&data,&tex));TRY(device->CreateShaderResourceView(tex.Get(),nullptr,&source));current=im;
    }
    // Opaque, unmodified frames can be sampled directly by D2D. Avoid a second full-size GPU surface.
    if(im->opaque&&!e.sepia&&!e.angle&&!e.flipX&&!e.flipY&&!e.width&&e.marks.empty()&&
       !e.crop.left&&!e.crop.top&&e.crop.right==1&&e.crop.bottom==1&&
       std::all_of(e.values.begin(),e.values.end(),[](float x){return x==0;})){
        preview.Reset();output.Reset();view.Reset();
        Ptr<ID3D11Resource> texture;source->GetResource(&texture);
        Ptr<IDXGISurface> surface;TRY(texture.As(&surface));
        auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        if(SUCCEEDED(dc->CreateBitmapFromDxgiSurface(surface.Get(),&props,&preview)))return true;
    }
    t.Width=sz.cx;t.Height=sz.cy;t.BindFlags|=D3D11_BIND_RENDER_TARGET;
    if(!output||!preview||preview->GetPixelSize().width!=t.Width||preview->GetPixelSize().height!=t.Height){
        preview.Reset();view.Reset();output.Reset();
        TRY(device->CreateTexture2D(&t,nullptr,&output));
        TRY(device->CreateRenderTargetView(output.Get(),nullptr,&view));
        Ptr<IDXGISurface> s;TRY(output.As(&s));TRY(bitmap(dc.Get(),s.Get(),false,&preview));
    }
    auto uv=[&](float x,float y){
        x-=.5f;y-=.5f;
        if(e.flipX)x=-x;if(e.flipY)y=-y;
        for(int i=0;i<e.angle;i++){std::swap(x,y);y=-y;}
        // Straighten about the full image center before applying the crop.
        x=e.crop.left+(x+.5f)*(e.crop.right-e.crop.left)-.5f;
        y=e.crop.top+(y+.5f)*(e.crop.bottom-e.crop.top)-.5f;
        float a=-e.values[10]*.78539816f,cs=cosf(a),sn=sinf(a);
        return Point{.5f+x*cs-y*sn*im->h/im->w,.5f+x*sn*im->w/im->h+y*cs};
    };
    auto o=uv(0,0),u=uv(1,0),v=uv(0,1);
    float params[20]={u.x-o.x,u.y-o.y,v.x-o.x,v.y-o.y,o.x,o.y,1.f/im->w,1.f/im->h};
    std::copy_n(e.values.begin(),10,params+8);
    params[18]=e.sepia?1.f:0.f;
    ctx->UpdateSubresource(constants.Get(),0,nullptr,params,0,0);
    ctx->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
    D3D11_VIEWPORT vp{0,0,float(sz.cx),float(sz.cy),0,1};ctx->RSSetViewports(1,&vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
    ctx->PSSetShaderResources(0,1,source.GetAddressOf());ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
    ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());ctx->Draw(3,0);
    ctx->OMSetRenderTargets(0,nullptr,nullptr);ID3D11ShaderResourceView* none=nullptr;ctx->PSSetShaderResources(0,1,&none);
    if(!e.marks.empty()){
        dc->SetTarget(preview.Get());dc->BeginDraw();
        for(auto& m:e.marks)stroke(m,0,0,float(sz.cx),float(sz.cy));
        auto hr=dc->EndDraw();dc->SetTarget(screen.Get());TRY(hr);
    }
    return true;
}
void Renderer::stroke(const Stroke& m,float x,float y,float W,float H){
    if(m.points.empty())return;
    float thick=std::max(.5f,std::min(W,H)*m.thickness/900);
    brush->SetColor(D2D1::ColorF(m.color,m.tool==2?.42f:1.f));
    auto p=[&](Point a){return Point{x+a.x*W,y+a.y*H};};
    auto a=p(m.points.front()),b=p(m.points.back());
    Rect r{std::min(a.x,b.x),std::min(a.y,b.y),std::max(a.x,b.x),std::max(a.y,b.y)};
    auto line=[&](Point u,Point v){dc->DrawLine(u,v,brush.Get(),thick);};
    if(m.tool==3)dc->DrawRectangle(r,brush.Get(),thick);
    else if(m.tool==4){
        line(a,b);float theta=atan2f(b.y-a.y,b.x-a.x);
        for(float t:{theta-.5f,theta+.5f})line(b,{b.x-6*thick*cosf(t),b.y-6*thick*sinf(t)});
    }else if(m.tool==5)dc->DrawEllipse(D2D1::Ellipse({(a.x+b.x)/2,(a.y+b.y)/2},(r.right-r.left)/2,(r.bottom-r.top)/2),brush.Get(),thick);
    else{
        if(m.tool==2)thick*=4;
        for(auto k:m.points){
            auto next=p(k);
            if(m.tool==1)dc->FillEllipse(D2D1::Ellipse(next,thick/2,thick/2),brush.Get());
            if(a.x!=next.x||a.y!=next.y)line(a,next);
            a=next;
        }
    }
}
Picture Renderer::readback()try{
    if(!output)return preview?current:Picture{};
    D3D11_TEXTURE2D_DESC t{};output->GetDesc(&t);t.Usage=D3D11_USAGE_STAGING;t.BindFlags=0;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    Ptr<ID3D11Texture2D> staging;
    if(FAILED(device->CreateTexture2D(&t,nullptr,&staging)))return {};
    auto im=std::make_shared<Frame>();if(!im->allocate(t.Width,t.Height))return {};
    ctx->CopyResource(staging.Get(),output.Get());D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)))return {};
    for(UINT j=0;j<t.Height;j++){
        auto row=(uint32_t*)((BYTE*)m.pData+j*m.RowPitch);
        for(UINT i=0;i<t.Width;i++){
            unsigned c=row[i],a=c>>24;
            if(a&&a<255){
                unsigned r=a<<24;
                for(int k=0;k<24;k+=8)r|=std::min(255u,((c>>k)&255)*255/a)<<k;
                c=r;
            }
            im->px[j*t.Width+i]=c;
        }
    }
    ctx->Unmap(staging.Get(),0);return im;
}catch(...){return {};}
}
