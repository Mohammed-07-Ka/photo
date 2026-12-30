#pragma once
#include "image.h"
#include <wrl/client.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <cmath>
namespace lp {
template<class T>using Ptr=Microsoft::WRL::ComPtr<T>;
using Point=D2D1_POINT_2F;
using Rect=D2D1_RECT_F;
struct Stroke {
    int tool=0;
    std::vector<Point> points;
    unsigned color=0xec444b;
    float thickness=5;
};
struct Edit {
    std::array<float,11> values{};
    int angle=0;
    bool flipX=false,flipY=false,sepia=false;
    Rect crop{0,0,1,1};
    unsigned width=0,height=0;
    int aspect=0,preset=0;
    std::vector<Stroke> marks;
    SIZE size(const Frame& frame)const;
};
struct Renderer {
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> ctx;
    Ptr<IDXGISwapChain1> swap;
    Ptr<ID2D1DeviceContext> dc;
    Ptr<ID2D1Bitmap1> screen,preview;
    Ptr<ID2D1SolidColorBrush> brush;
    Ptr<IDWriteFactory> dw;
    Ptr<ID3D11VertexShader> vs;
    Ptr<ID3D11PixelShader> ps;
    Ptr<ID3D11SamplerState> sampler;
    Ptr<ID3D11Buffer> constants;
    Ptr<ID3D11ShaderResourceView> source;
    Ptr<ID3D11Texture2D> output;
    Ptr<ID3D11RenderTargetView> view;
    Picture current;
    UINT w=0,h=0;
    bool init(HWND hwnd,bool software=false);
    bool resize(UINT x,UINT y);
    void trim();
    void clear();
    bool process(Picture frame,const Edit& edit);
    Picture readback();
    void stroke(const Stroke& mark,float x,float y,float width,float height);
};
}
