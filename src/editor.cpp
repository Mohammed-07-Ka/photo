#include "viewer.h"
namespace lp {
void setPreset(Edit& e,int preset){
    e.preset=preset;e.sepia=preset==5;
    std::fill_n(e.values.begin(),10,0.f);
    switch(preset){
    case 1:e.values[5]=-1;e.values[2]=.2f;break;
    case 2:e.values[6]=.55f;e.values[0]=.1f;break;
    case 3:e.values[6]=-.45f;e.values[2]=.12f;break;
    case 4:e.values[5]=.48f;e.values[2]=.18f;e.values[8]=.1f;break;
    case 6: // Vintage: reduce contrast, lift blacks and warm midtones.
        e.values[2]=-.14f;e.values[4]=.035f;e.values[5]=-.17f;e.values[6]=.17f;break;
    case 7: // Matte: soften both ends of the tone curve.
        e.values[3]=-.18f;e.values[4]=.24f;e.values[5]=-.08f;break;
    }
}
// Render only on entering Filters or changing geometry. Keep the small surfaces,
// reusing the full-resolution shader input without a GPU-to-CPU round trip.
void Viewer::filterCards(){
    Edit e=edit;
    auto s=e.size(*photo);
    float cardScale=256.f/std::max(s.cx,s.cy);
    e.width=std::max(1L,std::lround(cardScale*s.cx));
    e.height=std::max(1L,std::lround(cardScale*s.cy));
    for(int i=0;i<filterCount;i++){
        setPreset(e,i);
        if(!gpu.process(photo,e))break;
        cards[i]=gpu.preview;
        gpu.preview.Reset();gpu.view.Reset();gpu.output.Reset();
    }
}
void Viewer::drawSide(Rect area){
    const float d=dpi,W=width(area)/d,H=height(area)/d;
    fill(area,bar);
    if(!photo)return;
    auto box=[&](float x,float y,float w,float h){
        if(ar)x=W-x-w;
        float l=area.left+x*d,t=area.top+y*d;
        return Rect{l,t,l+w*d,t+h*d};
    };
    const float pad=18,B=W-2*pad;
    auto title=[&](float y,Str text){label(box(pad,y,B,24),text,fg,14,true,true);};
    auto rule=[&](float y){fill(box(pad,y,B,1/d),edge);};
    auto tile=[&](Rect r,int id,bool active){
        hits.push_back({r,id});
        if(active||hover==id||pressed==id)fill(r,pressed==id?edge:active?tint:button,6);
        if(active)ring(r,accent,6,d);
        return active?accent:fg;
    };
    if(panel==1){
        label(box(pad,7,B-36,37),tr(L"File info",L"معلومات الملف"),fg,19,true,true);
        chip(box(W-48,9,34,34),CloseIcon,L"");
        rule(51);
        label(box(pad,56,B,27),name(path),fg,14,true,true);
        auto w=photo->sourceW?photo->sourceW:photo->w,h=photo->sourceH?photo->sourceH:photo->h;
        Str details=num(w)+L" × "+num(h)+L" px";
        if(index>=0&&index<int(files.size())&&files[index].size)
            details+=L"     "+num(int((files[index].size+512)/1024))+L" KB";
        label(box(pad,81,B,22),details,sub,12,true);
        float plot=std::clamp(H-380,38.f,104.f);
        title(110,photo->reduced?tr(L"Preview histogram",L"مدرج المعاينة"):tr(L"Histogram",L"المدرج التكراري"));
        auto chart=box(pad,141,B,plot);fill(chart,bg,6);
        for(int i=1;i<4;i++){
            float x=chart.left+width(chart)*i/4;
            line({x,chart.top},{x,chart.bottom},edge);
        }
        unsigned peak=1;
        for(auto n:photo->hist)peak=std::max(peak,n);
        for(int i=0;i<256;i++){
            float a=roundf(chart.left+width(chart)*i/256),b=roundf(chart.left+width(chart)*(i+1)/256);
            float y=(plot-7)*d*sqrtf(float(photo->hist[i])/peak);
            fill({a,chart.bottom-y,b,chart.bottom},accent);
        }
        float y=plot+154;
        title(y,L"EXIF");y+=29;
        if(!photo->gps.empty()){
            chip(box(W-130,y-31,114,28),Gps,gps?tr(L"Hide GPS",L"إخفاء GPS"):tr(L"Show GPS",L"إظهار GPS"),gps);
        }
        Str fields=photo->info;
        if(gps)fields+=L"GPS  "+photo->gps+L"\n";
        if(fields.empty())label(box(pad,y,B,28),tr(L"No camera data",L"لا توجد بيانات كاميرا"),sub,13,true);
        int count=int(std::count(fields.begin(),fields.end(),L'\n'));
        float step=std::min(29.f,(H-y-7)/std::max(count,1));
        while(!fields.empty()){
            auto end=fields.find(L'\n'),split=fields.find(L"  ");
            if(end==Str::npos||split>=end)break;
            auto key=fields.substr(0,split);
            if(ar){
                if(key==L"Camera")key=L"الكاميرا";else if(key==L"Date")key=L"التاريخ";
                else if(key==L"Lens")key=L"العدسة";else if(key==L"Orientation")key=L"الاتجاه";
            }
            if(key==L"f/")key=tr(L"Aperture",L"الفتحة");
            else if(key==L"sec")key=tr(L"Shutter (s)",L"الغالق (ث)");
            else if(key==L"mm")key=tr(L"Focal (mm)",L"البعد (مم)");
            label(box(pad,y,83,step),key,sub,12,true);
            label(box(pad+86,y,B-86,step),fields.substr(split+2,end-split-2),fg,13,true);
            fields.erase(0,end+1);y+=step;
        }
        return;
    }
    const Str tabs[]={tr(L"Crop",L"قص"),tr(L"Adjustment",L"ضبط"),tr(L"Filter",L"فلاتر"),tr(L"Markup",L"رسم")};
    for(int i=0;i<4;i++){
        float x=W*i/4,w=W/4;
        int id=TabCrop+i;
        bool active=tab==id;
        auto cell=box(x+2,5,w-4,54);
        hits.push_back({cell,id});
        if(hover==id||pressed==id)fill(cell,pressed==id?edge:button,6);
        icon(box(x,8,w,23),id,active?accent:fg,20);
        label(box(x,31,w,23),tabs[i],active?accent:fg,W<310?11.5f:12.5f,false,active);
        if(active)fill(box(x+w*.28f,60,w*.44f,3),accent,1.5f);
    }
    fill(box(0,63,W,1/d),edge);
    float step=std::min(45.f,(H-80)/10);
    auto control=[&](int i,Str text,float y,bool compact){
        float v=edit.values[i];
        bool oneSided=i==8||i==9;
        Str amount=num(int(roundf(v*(i==10?45:100))))+(i==10?L"°":L"");
        float h=compact?step:21;
        label(box(pad,y,compact?80:B-47,h),text,fg,13,true);
        label(box(W-pad-40,y,40,h),amount,v?accent:sub,12);
        track(compact?box(pad+85,y,B-136,h):box(pad+7,y+20,B-14,19),
              Adjust+i,oneSided?v:(v+1)/2,oneSided?0:.5f);
    };
    if(tab==TabAdjust){
        const Str labels[]={tr(L"Brightness",L"السطوع"),tr(L"Exposure",L"التعريض"),tr(L"Contrast",L"التباين"),
            tr(L"Highlights",L"الإضاءات"),tr(L"Shadows",L"الظلال"),tr(L"Saturation",L"التشبع"),
            tr(L"Warmth",L"الحرارة"),tr(L"Tint",L"الصبغة"),tr(L"Sharpness",L"الحدة"),tr(L"Vignette",L"تعتيم الحواف")};
        for(int i=0;i<10;i++)control(i,labels[i],70+i*step,step<39);
    }else if(tab==TabCrop){
        bool compact=H<435;
        float y=compact?70.f:80.f;
        title(y,tr(L"Aspect ratio",L"نسبة الأبعاد"));y+=31;
        const Str labels[]={tr(L"Free",L"حر"),tr(L"Original",L"الأصل"),L"16:9",L"9:16",L"4:3",L"3:2",L"5:4",L"1:1"};
        float cell=(B+6)/4,h=compact?43.f:56.f;
        for(int i=0;i<8;i++){
            auto r=box(pad+i%4*cell,y+i/4*(h+6),cell-6,h);
            auto c=tile(r,Ratio+i,edit.aspect==i);
            float x=(r.left+r.right)/2,cy=r.top+(h-21)*d/2;
            float k=i==1?float(photo->w)/photo->h:aspects[i];
            if(i==1&&edit.angle%2)k=1/k;
            float a=(compact?7.f:9.f)*d;
            if(!i)icon({r.left,r.top,r.right,r.bottom-21*d},TabCrop,c,16);
            else{
                float u=a*std::min(k,1.f),v=a*std::min(1/k,1.f);
                ring({x-u,cy-v,x+u,cy+v},c,1,1.25f*d);
            }
            label({r.left,r.bottom-23*d,r.right,r.bottom},labels[i],c,12);
        }
        y+=2*h+(compact?18:28);
        rule(y);y+=compact?8:17;
        control(10,tr(L"Straighten",L"تصحيح الميل"),y,false);
        y+=compact?51:66;
        int ids[]={Rotate,FlipX,FlipY,Resize};
        Str tools[]={tr(L"Rotate",L"تدوير"),tr(L"Flip X",L"قلب أفقي"),tr(L"Flip Y",L"قلب رأسي"),tr(L"Resize",L"الحجم")};
        for(int i=0;i<4;i++){
            float x=pad+i*cell;
            tile(box(x,y,cell-6,55),ids[i],false);
            icon(box(x,y+3,cell-6,26),ids[i],fg,20);
            label(box(x,y+29,cell-6,23),tools[i],fg,12);
        }
        y+=compact?58:69;
        auto s=edit.size(*photo);
        if(drag==-3){
            s.cx=std::max(1L,std::lround(width(selection)/scale));
            s.cy=std::max(1L,std::lround(height(selection)/scale));
        }
        label(box(pad,y,B,24),num(s.cx)+L" × "+num(s.cy)+L" px",sub,13);
    }else if(tab==TabFilter){
        const Str names[]={tr(L"Natural",L"طبيعي"),tr(L"Noir",L"أبيض وأسود"),tr(L"Warm",L"دافئ"),tr(L"Cool",L"بارد"),tr(L"Vivid",L"زاهٍ"),
            tr(L"Sepia",L"سيبيا"),tr(L"Vintage",L"عتيق"),tr(L"Matte",L"مطفأ")};
        static_assert(std::size(names)==filterCount);
        float cell=(B+12)/2,h=std::min(120.f,(H-78)/4);
        for(int i=0;i<filterCount;i++){
            float x=pad+i%2*cell,y=73+i/2*h;
            unsigned c=tile(box(x,y,cell-12,h-5),Filter+i,edit.preset==i);
            Rect r=box(x+5,y+4,cell-22,h-33);
            if(cards[i]){
                auto s=cards[i]->GetSize();
                float k=std::min(width(r)/s.width,height(r)/s.height);
                float a=(r.left+r.right-k*s.width)/2,b=(r.top+r.bottom-k*s.height)/2;
                gpu.dc->DrawBitmap(cards[i].Get(),D2D1::RectF(a,b,a+k*s.width,b+k*s.height));
            }
            label(box(x,y+h-29,cell-12,23),names[i],c,13);
        }
    }else{
        float gap=std::clamp((H-355)/6,3.f,18.f);
        float cell=(B+8)/3;
        const int tools[]={1,2,6,3,4,5};
        const Str labels[]={tr(L"Pen",L"قلم"),tr(L"Highlighter",L"تمييز"),tr(L"Eraser",L"ممحاة"),
            tr(L"Rectangle",L"مستطيل"),tr(L"Arrow",L"سهم"),tr(L"Ellipse",L"بيضاوي")};
        for(int i=0;i<6;i++){
            float x=pad+i%3*cell,y=68+gap+i/3*65;
            int id=Tool+tools[i];auto c=tile(box(x,y,cell-8,58),id,tool==tools[i]);
            icon(box(x,y+4,cell-8,27),id,c,21);
            label(box(x,y+31,cell-8,23),labels[i],c,12);
        }
        float y=198+2*gap;
        rule(y);y+=gap;
        title(y,tr(L"Color",L"اللون"));y+=26;
        for(int i=0;i<8;i++){
            Rect r=box(pad+i*B/8,y,B/8,34);
            hits.push_back({r,Swatch+i});
            Point p{(r.left+r.right)/2,(r.top+r.bottom)/2};
            float radius=(hover==Swatch+i?11.5f:10.5f)*d;
            auto circle=D2D1::Ellipse(p,radius,radius);
            gpu.brush->SetColor(D2D1::ColorF(penColors[i]));gpu.dc->FillEllipse(circle,gpu.brush.Get());
            gpu.brush->SetColor(D2D1::ColorF(sub));gpu.dc->DrawEllipse(circle,gpu.brush.Get(),1);
            if(inkColor==i){
                gpu.brush->SetColor(D2D1::ColorF(accent));
                gpu.dc->DrawEllipse(D2D1::Ellipse(p,14*d,14*d),gpu.brush.Get(),2*d);
            }
        }
        y+=37+gap;
        title(y,tr(L"Thickness",L"السماكة"));
        label(box(W-pad-38,y,38,24),num(int(inkWidth)),accent,13);
        track(box(pad+8,y+25,B-16,24),InkSize,(inkWidth-1)/19);
        if(y+88<H)fill(box(W/2-53,y+72-inkWidth/2,106,inkWidth),penColors[inkColor],10);
    }
}
}
