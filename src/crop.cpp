#include "viewer.h"
namespace lp {
// Crop coordinates live in the unrotated source. Grips live in screen pixels.
Rect Viewer::cropRect()const{
    auto project=[&](Point p){
        for(int i=0;i<edit.angle;i++)p={1-p.y,p.x};
        if(edit.flipX)p.x=1-p.x;
        if(edit.flipY)p.y=1-p.y;
        return Point{image.left+p.x*width(image),image.top+p.y*height(image)};
    };
    auto a=project({edit.crop.left,edit.crop.top}),b=project({edit.crop.right,edit.crop.bottom});
    return {std::min(a.x,b.x),std::min(a.y,b.y),std::max(a.x,b.x),std::max(a.y,b.y)};
}
void Viewer::commitCrop(Rect r){
    auto unproject=[&](float x,float y){
        Point p{std::clamp((x-image.left)/width(image),0.f,1.f),std::clamp((y-image.top)/height(image),0.f,1.f)};
        if(edit.flipX)p.x=1-p.x;
        if(edit.flipY)p.y=1-p.y;
        for(int i=0;i<edit.angle;i++)p={p.y,1-p.x};
        return p;
    };
    auto a=unproject(r.left,r.top),b=unproject(r.right,r.bottom);
    edit.crop={std::min(a.x,b.x),std::min(a.y,b.y),std::max(a.x,b.x),std::max(a.y,b.y)};
    edit.width=edit.height=0;
}
static float aspect(const Edit& edit,Rect image){
    return edit.aspect==1?width(image)/height(image):aspects[edit.aspect];
}
void Viewer::chooseRatio(int id){
    if(width(image)<=0||height(image)<=0)return;
    record();edit.aspect=id;
    if(!id)return;
    float k=aspect(edit,image);
    float w=std::min(width(image),height(image)*k),h=w/k;
    float l=(image.left+image.right-w)/2,t=(image.top+image.bottom-h)/2;
    commitCrop({l,t,l+w,t+h});
}
int Viewer::grip(Point p)const{
    if(!cropping()||!photo||!inside(stage,p))return 0;
    Rect r=cropRect();
    float d=10*dpi;
    if(p.x<r.left-d||p.x>r.right+d||p.y<r.top-d||p.y>r.bottom+d)return 0;
    int x=fabsf(p.x-r.left)<d?1:fabsf(p.x-r.right)<d?2:0;
    int y=fabsf(p.y-r.top)<d?4:fabsf(p.y-r.bottom)<d?8:0;
    return x||y?x|y:16;
}
void Viewer::updateCrop(Point p){
    Rect r=cropStart;
    float dx=p.x-down.x,dy=p.y-down.y;
    if(handle==16){
        dx=std::clamp(dx,std::min(0.f,image.left-r.left),std::max(0.f,image.right-r.right));
        dy=std::clamp(dy,std::min(0.f,image.top-r.top),std::max(0.f,image.bottom-r.bottom));
        selection={r.left+dx,r.top+dy,r.right+dx,r.bottom+dy};return;
    }
    int x=handle&1?-1:handle&2?1:0,y=handle&4?-1:handle&8?1:0;
    float u=x<0?r.right:x>0?r.left:(r.left+r.right)*.5f;
    float v=y<0?r.bottom:y>0?r.top:(r.top+r.bottom)*.5f;
    float boundW=x<0?u-image.left:x>0?image.right-u:2*std::min(u-image.left,image.right-u);
    float boundH=y<0?v-image.top:y>0?image.bottom-v:2*std::min(v-image.top,image.bottom-v);
    float w=width(r)+dx*x,h=height(r)+dy*y,k=aspect(edit,image);
    float limit=24*dpi;
    if(k>0){
        if(!x||(y&&fabsf(dx)<fabsf(dy)*k))w=h*k;
        w=std::min(std::min(boundW,boundH*k),std::max(w,limit*std::max(k,1.f)));
        h=w/k;
    }else{
        if(x)w=std::min(boundW,std::max(w,limit));
        if(y)h=std::min(boundH,std::max(h,limit));
    }
    float l=u-(1-x)*w*.5f,t=v-(1-y)*h*.5f;
    if(w>0&&h>0)selection={l,t,l+w,t+h};
}
void Viewer::drawCrop(){
    Rect r=drag==-3?selection:cropRect();
    auto brush=gpu.brush.Get();auto dc=gpu.dc.Get();
    brush->SetColor(D2D1::ColorF(0x000000,.60f));
    auto shade=[&](Rect b){if(width(b)>0&&height(b)>0)dc->FillRectangle(b,brush);};
    shade({image.left,image.top,image.right,r.top});shade({image.left,r.bottom,image.right,image.bottom});
    shade({image.left,r.top,r.left,r.bottom});shade({r.right,r.top,image.right,r.bottom});
    if(drag==-3){
        brush->SetColor(D2D1::ColorF(0xffffff,.75f));
        for(int i=1;i<3;i++){
            float x=r.left+width(r)*i/3,y=r.top+height(r)*i/3;
            dc->DrawLine({x,r.top},{x,r.bottom},brush,dpi);
            dc->DrawLine({r.left,y},{r.right,y},brush,dpi);
        }
    }
    float a=std::min(17*dpi,std::min(width(r),height(r))*.22f);
    float mx=(r.left+r.right)/2,my=(r.top+r.bottom)/2;
    for(bool shadow:{true,false}){
        brush->SetColor(D2D1::ColorF(shadow?0:0xffffff,shadow?.45f:1.f));
        dc->DrawRectangle(r,brush,dpi+(shadow?1.5f:0.f));
        float weight=(shadow?5.f:3.f)*dpi;
        for(int dir:{-1,1}){
            float x=dir<0?r.left:r.right,y=dir<0?r.top:r.bottom;
            dc->DrawLine({mx-a/2,y},{mx+a/2,y},brush,weight);
            dc->DrawLine({x,my-a/2},{x,my+a/2},brush,weight);
            for(int sy:{-1,1}){
                float top=sy<0?r.top:r.bottom;
                dc->DrawLine({x+dir*weight/2,top},{x-dir*a,top},brush,weight);
                dc->DrawLine({x,top},{x,top-sy*a},brush,weight);
            }
        }
    }
}
}
