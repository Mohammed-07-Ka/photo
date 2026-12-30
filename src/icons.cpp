#include "viewer.h"

namespace lp {
// Each icon uses the same 20-DIP grid. Geometries are device-independent and
// stay cached across paints; only the final transform depends on monitor DPI.
void Viewer::icon(Rect box,int id,unsigned color,float size){
    auto dc=gpu.dc.Get();
    auto& geometry=icons[id];
    if(!geometry){
        Ptr<ID2D1Factory> factory;dc->GetFactory(&factory);
        if(!roundPen){
            constexpr auto cap=D2D1_CAP_STYLE_ROUND;
            auto style=D2D1::StrokeStyleProperties(cap,cap,cap,D2D1_LINE_JOIN_ROUND);
            factory->CreateStrokeStyle(style,nullptr,0,&roundPen);
        }
        if(FAILED(factory->CreatePathGeometry(&geometry)))return;
        Ptr<ID2D1GeometrySink> s;
        if(FAILED(geometry->Open(&s))){geometry.Reset();return;}
        auto start=[&](Point a){s->BeginFigure(a,D2D1_FIGURE_BEGIN_HOLLOW);};
        auto end=[&]{s->EndFigure(D2D1_FIGURE_END_OPEN);};
        auto poly=[&](std::initializer_list<Point> p){
            start(*p.begin());s->AddLines(p.begin()+1,UINT(p.size()-1));end();
        };
        auto arc=[&](float x,float y,float r){
            start({x-r,y});
            for(int i:{1,-1})
                s->AddArc(D2D1::ArcSegment({x+i*r,y},{r,r},0,D2D1_SWEEP_DIRECTION_CLOCKWISE,D2D1_ARC_SIZE_SMALL));
            end();
        };
        auto rect=[&](float l,float t,float r,float b){poly({{l,t},{r,t},{r,b},{l,b},{l,t}});};
        switch(id){
        case Folder:poly({{2,6.5},{2,4},{8,4},{10,6},{18,6},{18,16},{2,16},{2,6.5},{18,6.5}});break;
        case Open:rect(2,3,18,17);arc(7,7.5f,1.3f);poly({{2,14},{6,11},{9,13.5},{13,9},{18,14}});break;
        case ToggleEdit:case Tool+1:poly({{3,17},{4,13},{14.5,2.5},{17.5,5.5},{7,16},{3,17}});poly({{12.5,4.5},{15.5,7.5}});break;
        case Rotate:
            start({16,7});s->AddBezier(D2D1::BezierSegment({12,-.4f},{2,3},{3,11}));
            s->AddBezier(D2D1::BezierSegment({4,19},{15,19.5f},{17,11}));end();
            poly({{11.5,7},{16.5,7},{16.5,2}});break;
        case Info:arc(10,10,7.7f);poly({{10,9.5},{10,14}});poly({{10,6},{10,6.4f}});break;
        case More:for(float x:{4.f,10.f,16.f})arc(x,10,.55f);break;
        case Strip:rect(2,3,18,17);poly({{2,12},{18,12}});for(float x:{7.f,13.f})poly({{x,12},{x,17}});break;
        case Slides:case Play:poly({{5,3},{16,10},{5,17},{5,3}});break;
        case PauseIcon:poly({{6,3},{6,17}});poly({{14,3},{14,17}});break;
        case Plus:poly({{10,3},{10,17}});[[fallthrough]];
        case Minus:poly({{3,10},{17,10}});break;
        case Fullscreen:case Fit:
            for(float i:{-1.f,1.f})for(float j:{-1.f,1.f}){
                float x=10+i*7.5f,y=10+j*(id==Fit?6:7.5f);
                poly({{x-4*i,y},{x,y},{x,y-3*j}});
            }
            if(id==Fit)rect(6,8,14,12);
            break;
        case LeftIcon:poly({{12.5,4},{6.5,10},{12.5,16}});break;
        case RightIcon:poly({{7.5,4},{13.5,10},{7.5,16}});break;
        case ChevronDown:poly({{4,7},{10,13},{16,7}});break;
        case CloseIcon:poly({{4,4},{16,16}});poly({{4,16},{16,4}});break;
        case Undo:case Redo:case Reset:{
            float d=id==Redo?-1.f:1.f;
            start({10-7*d,7});s->AddLine({10+2*d,7});
            s->AddBezier(D2D1::BezierSegment({10+9*d,7},{10+9*d,16},{10+2*d,16}));
            s->AddLine({10-2*d,16});end();
            poly({{10-3*d,3},{10-7*d,7},{10-3*d,11}});break;
        }
        case Compare:rect(2,4,18,16);poly({{10,2},{10,18}});poly({{5,7},{5,13}});break;
        case FlipX:poly({{10,2},{10,18}});poly({{7,5},{7,15},{2,15},{7,5}});poly({{13,5},{13,15},{18,15},{13,5}});break;
        case FlipY:poly({{2,10},{18,10}});poly({{5,7},{15,7},{15,2},{5,7}});poly({{5,13},{15,13},{15,18},{5,13}});break;
        case Resize:rect(2,8,12,18);poly({{10,10},{17,3},{17,8}});poly({{12,3},{17,3}});break;
        case TabCrop:poly({{5,2},{5,15},{18,15}});poly({{2,5},{15,5},{15,18}});break;
        case TabAdjust:
            for(int y:{4,10,16}){
                float x=y==10?13.f:7.f,Y=float(y);arc(x,Y,2);poly({{2,Y},{x-2,Y}});poly({{x+2,Y},{18,Y}});
            }break;
        case TabFilter:arc(10,6.5f,4.3f);arc(6,13,4.3f);arc(14,13,4.3f);break;
        case TabMarkup:poly({{3,14},{6,7},{15,2},{18,5},{13,14},{6,17},{3,14},{2,18},{6,17}});
            poly({{6,7},{13,14}});arc(8,12,1);break;
        case Tool+2:poly({{3,15},{7,11},{6,10},{14,2},{18,6},{10,14},{9,13},{6,16},{3,15}});poly({{2,18},{11,18}});break;
        case Tool+3:rect(2,4,18,16);break;
        case Tool+4:poly({{3,17},{16,4},{16,12}});poly({{8,4},{16,4}});break;
        case Tool+5:arc(10,10,7.5f);break;
        case Tool+6:poly({{2,12},{12,2},{18,8},{9,17},{7,17},{2,12}});poly({{6,8},{12,14}});poly({{9,17},{18,17}});break;
        case DeleteItem:poly({{2,5},{18,5}});poly({{5,5},{6,17},{14,17},{15,5}});poly({{8,3},{12,3}});break;
        case Copy:rect(7,6,17,17);poly({{13,3},{3,3},{3,13}});break;
        case Print:rect(5,12,15,18);poly({{5,14},{2,14},{2,7},{18,7},{18,14},{15,14}});rect(5,2,15,7);break;
        case Save:case SaveOptions:poly({{3,3},{14,3},{17,6},{17,17},{3,17},{3,3}});rect(6,11,14,17);poly({{7,3},{7,7},{12,7},{12,3}});break;
        case MoonIcon:start({10,2});
            s->AddBezier(D2D1::BezierSegment({-1,3},{0,19},{11,18}));
            s->AddBezier(D2D1::BezierSegment({14,18},{17,16},{18,12}));
            s->AddBezier(D2D1::BezierSegment({11,15},{6,8},{10,2}));end();break;
        case Theme:arc(10,10,4);for(int i=0;i<8;i++){
            float c=cosf(i*.785398f),t=sinf(i*.785398f);poly({{10+6.5f*c,10+6.5f*t},{10+8.5f*c,10+8.5f*t}});}
            break;
        case Language:arc(10,10,8);poly({{2,10},{18,10}});start({10,2});
            s->AddBezier(D2D1::BezierSegment({5,5},{5,15},{10,18}));s->AddBezier(D2D1::BezierSegment({15,15},{15,5},{10,2}));end();break;
        }
        if(FAILED(s->Close())){geometry.Reset();return;}
    }
    float k=size*dpi/20.f;
    float x=roundf((box.left+box.right)*.5f),y=roundf((box.top+box.bottom)*.5f);
    D2D1_MATRIX_3X2_F old;dc->GetTransform(&old);
    dc->SetTransform(D2D1::Matrix3x2F(k,0,0,k,x-10*k,y-10*k));
    gpu.brush->SetColor(D2D1::ColorF(color));
    dc->DrawGeometry(geometry.Get(),gpu.brush.Get(),1.5f*dpi/k,roundPen.Get());
    dc->SetTransform(old);
}
}
