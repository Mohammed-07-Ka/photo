#include "viewer.h"
namespace lp {
using C=D2D1::ColorF;
static unsigned rgb(int id){
    auto c=GetSysColor(id);return (GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
}
void Viewer::palette(){
    HIGHCONTRASTW high{sizeof high};SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof high,&high,0);
    hc=(high.dwFlags&HCF_HIGHCONTRASTON)!=0;
    DWORD light=1,len=sizeof light;
    RegGetValueW(HKEY_CURRENT_USER,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&len);
    dark=theme==1||(theme==0&&!light);
    bg=hc?rgb(COLOR_WINDOW):dark?0x121315:0xf6f7f9;
    bar=hc?bg:dark?0x202124:0xffffff;
    button=hc?bg:dark?0x303236:0xeef0f4;
    fg=hc?rgb(COLOR_WINDOWTEXT):dark?0xf6f7fa:0x17191e;
    sub=hc?fg:dark?0xb8c0c9:0x505960;
    accent=hc?rgb(COLOR_HIGHLIGHT):dark?0x83caff:0x0667b6;
    BOOL on=dark&&!hc;
    if(FAILED(DwmSetWindowAttribute(win,20,&on,sizeof on)))DwmSetWindowAttribute(win,19,&on,sizeof on);
    fonts.clear();redraw();
}
void Viewer::fill(Rect r,unsigned c,float radius){
    gpu.brush->SetColor(C(c));
    if(radius)gpu.dc->FillRoundedRectangle(D2D1::RoundedRect(r,radius*dpi,radius*dpi),gpu.brush.Get());
    else gpu.dc->FillRectangle(r,gpu.brush.Get());
}
void Viewer::label(Rect r,Str text,unsigned color,float size,bool leading,bool bold){
    if(text.empty()||width(r)<1)return;
    auto& fmt=fonts[int(size)*2+int(bold)];
    if(!fmt){
        if(FAILED(gpu.dw->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
             DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size*dpi,ar?L"ar":L"en-US",&fmt)))return;
        fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmt->SetReadingDirection(ar?DWRITE_READING_DIRECTION_RIGHT_TO_LEFT:DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    }
    fmt->SetTextAlignment(leading?DWRITE_TEXT_ALIGNMENT_LEADING:DWRITE_TEXT_ALIGNMENT_CENTER);
    gpu.brush->SetColor(C(color));
    gpu.dc->DrawText(text.c_str(),UINT(text.size()),fmt.Get(),r,gpu.brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Viewer::chip(Rect r,int id,Str text,bool active){
    hits.push_back({r,id});
    fill(r,active?accent:hover==id?(hc?accent:dark?0x484c52:0xdde7f1):button,6);
    auto col=active||(hc&&id==hover)?(hc?rgb(COLOR_HIGHLIGHTTEXT):dark?0x102232:0xffffff):fg;
    label(r,text,col,text.size()<3?16.f:13.f,false,true);
}
void Viewer::drawStrip(Rect r){
    fill(r,bar);float cell=72*dpi;
    int count=std::max(1,int(width(r)/cell));
    first=std::clamp(first,0,std::max(0,int(files.size())-count));
    int end=std::min(first+count,int(files.size()));
    float x=(width(r)-(end-first)*cell)/2;
    thumbnails(count);
    for(int j=first;j<end;j++,x+=cell){
        int i=ar?end-1-(j-first):j;
        float y=r.top+6*dpi;
        Rect box{x+2*dpi,y,x+cell-2*dpi,y+68*dpi};
        hits.push_back({box,Thumb+i});fill(box,i==index?accent:hover==Thumb+i?sub:button,6);
        float pad=2*dpi;
        fill({box.left+pad,y+pad,box.right-pad,box.bottom-pad},bg,5);
        auto it=thumbs.find(files[i].path);
        if(it==thumbs.end()||!it->second){label(box,num(i+1),sub);continue;}
        auto& t=*it->second;
        Ptr<ID2D1Bitmap> b;
        auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
        if(SUCCEEDED(gpu.dc->CreateBitmap({t.w,t.h},t.px.data(),t.w*4,props,&b))){
            float k=60*dpi/std::max(t.w,t.h),a=(box.left+box.right-k*t.w)/2,c=(box.top+box.bottom-k*t.h)/2;
            gpu.dc->DrawBitmap(b.Get(),D2D1::RectF(a,c,a+k*t.w,c+k*t.h));
        }
    }
}
void Viewer::drawImage(Rect area){
    stage=area;auto dc=gpu.dc.Get();
    if(!photo||!gpu.preview){
        if(error.empty()&&!busy&&!scanning){
            float x=(area.left+area.right)/2,y=(area.top+area.bottom)/2;
            label({area.left,y-96*dpi,area.right,y-44*dpi},L"Local Photos",fg,28,false,true);
            label({area.left,y-39*dpi,area.right,y-8*dpi},tr(L"Drop a photo or folder here",L"أسقط صورة أو مجلدًا هنا"),sub,15);
            chip({x-126*dpi,y+18*dpi,x-4*dpi,y+58*dpi},Open,tr(L"Open photo",L"فتح صورة"),true);
            chip({x+4*dpi,y+18*dpi,x+126*dpi,y+58*dpi},Folder,tr(L"Open folder",L"فتح مجلد"));
        }else label(area,error.empty()?tr(L"Loading…",L"جارٍ التحميل…"):error,sub);
        return;
    }
    auto sz=gpu.preview->GetPixelSize();
    scale=zoom?zoom:std::min({1.f,width(area)/sz.width,height(area)/sz.height});
    float W=scale*sz.width,H=scale*sz.height;
    float maxX=std::max(0.f,(W-width(area))/2),maxY=std::max(0.f,(H-height(area))/2);
    panX=std::clamp(panX,-maxX,maxX);panY=std::clamp(panY,-maxY,maxY);
    float x=roundf((area.left+area.right-W)/2+panX),y=roundf((area.top+area.bottom-H)/2+panY);
    image={x,y,x+W,y+H};
    dc->PushAxisAlignedClip(area,D2D1_ANTIALIAS_MODE_ALIASED);
    dc->DrawBitmap(gpu.preview.Get(),image,1,scale==1?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    if(drag==-2)gpu.stroke(ink,x,y,W,H);
    if(drag==-3){
        gpu.brush->SetColor(C(accent));dc->DrawRectangle(Rect{std::min(down.x,previous.x),std::min(down.y,previous.y),std::max(down.x,previous.x),std::max(down.y,previous.y)},gpu.brush.Get(),2*dpi);
    }
    dc->PopAxisAlignedClip();
    if(!full&&!tool&&files.size()>1){
        float mid=(area.top+area.bottom)/2;
        if((ar?index+1<int(files.size()):index>0))chip({area.left+8*dpi,mid-21*dpi,area.left+40*dpi,mid+21*dpi},ar?Next:Prev,L"‹");
        if((ar?index>0:index+1<int(files.size())))chip({area.right-40*dpi,mid-21*dpi,area.right-8*dpi,mid+21*dpi},ar?Prev:Next,L"›");
    }
}
void Viewer::drawSide(Rect area){
    fill(area,bar);float x=area.left+12*dpi,X=area.right-12*dpi,y=area.top+8*dpi;
    auto row=[&](float height){float start=y;y+=height*dpi;return Rect{x,start,X,y-3*dpi};};
    label(row(30),panel==1?tr(L"Image details",L"تفاصيل الصورة"):tr(L"Edit photo",L"تحرير الصورة"),fg,17,true,true);
    if(!photo)return;
    if(panel==1){
        label(row(27),name(path),fg,14,true,true);
        label(row(24),num(photo->w)+L" × "+num(photo->h)+L" px",sub,13,true);
        if(index<int(files.size()))label(row(22),std::to_wstring(files[index].size/1024)+L" KiB",sub,13,true);
        label(row(23),tr(L"Luminance",L"السطوع"),fg,13,true);
        auto r=row(64);fill(r,bg,4);
        auto peak=*std::max_element(photo->hist.begin(),photo->hist.end());
        for(int i=0;i<256&&peak;i++){
            float v=sqrtf(float(photo->hist[i])/peak);
            fill({x+width(r)*i/256,r.bottom-height(r)*v,x+width(r)*(i+1)/256,r.bottom},accent);
        }
        if(!photo->gps.empty())chip(row(32),Gps,gps?photo->gps:tr(L"Show GPS",L"عرض الإحداثيات"),gps);
        size_t at=0;
        while(at<photo->info.size()&&y+20*dpi<area.bottom){
            auto end=photo->info.find(L'\n',at);
            label(row(21),photo->info.substr(at,end-at),fg,12,true);if(end==Str::npos)break;at=end+1;
        }
        return;
    }
    float step=std::clamp((height(area)/dpi-45)/17.f,19.f,32.f);
    auto group=[&](std::initializer_list<std::pair<int,Str>> buttons){
        auto r=row(step);float w=width(r)/buttons.size();int i=0;
        for(auto& [cmd,s]:buttons){
            int j=ar?int(buttons.size())-1-i:i;
            chip({x+w*j,r.top,x+w*(j+1)-3*dpi,r.bottom},cmd,s,
                (cmd==Compare&&compare)||(cmd==Crop&&tool==-1)||(cmd==Markup&&tool>0)||(cmd==Metadata&&keep)||cmd==Save);++i;
        }
    };
    group({{Undo,L"↶"},{Redo,L"↷"},{Compare,tr(L"Before",L"قبل")},{Reset,tr(L"Reset",L"ضبط")}});
    group({{Crop,tr(L"Crop",L"قص")},{Rotate,L"↻"},{FlipX,L"↔"},{FlipY,L"↕"},{Resize,tr(L"Size",L"حجم")}});
    group({{Markup,tr(L"Draw",L"رسم")},{Presets,tr(L"Filters",L"فلاتر")},{Metadata,L"EXIF "+Str(keep?L"✓":L"−")}});
    static const wchar_t* en[]={L"Brightness",L"Exposure",L"Contrast",L"Highlights",L"Shadows",L"Saturation",L"Warmth",L"Tint",L"Sharpness",L"Vignette",L"Straighten"};
    static const wchar_t* arabic[]={L"السطوع",L"التعريض",L"التباين",L"الإضاءات",L"الظلال",L"التشبع",L"الحرارة",L"الصبغة",L"الحدة",L"التظليل",L"الميل"};
    for(int i=0;i<11;i++){
        auto r=row(step);
        label({x,r.top,x+82*dpi,r.bottom},ar?arabic[i]:en[i],fg,12,true);
        label({X-34*dpi,r.top,X,r.bottom},num(int(roundf(edit.values[i]*(i==10?45:100)))),sub,11);
        float y0=(r.top+r.bottom)*.5f,L=x+87*dpi,R=X-40*dpi;
        fill({L,y0-dpi,R,y0+dpi},sub);
        auto v=edit.values[i];float p=L+(R-L)*((i==8||i==9)?v:(1+v)*.5f);
        fill({p-4*dpi,y0-6*dpi,p+4*dpi,y0+6*dpi},accent,4);
        hits.push_back({{L,r.top,R,r.bottom},Adjust+i});
    }
    group({{Save,tr(L"Save copy",L"حفظ نسخة")},{Overwrite,tr(L"Replace…",L"استبدال…")}});
    label(row(step),tool==-1?tr(L"Drag on the image to crop",L"اسحب على الصورة للقص"):tool?tr(L"Draw • Esc to finish",L"ارسم • Esc للإنهاء"):tr(L"EXIF − removes location",L"EXIF − يحذف الموقع"),sub,11);
}
void Viewer::paint(){
    if(!gpu.screen)return;
    if(refresh&&photo){
        refresh=false;
        if(!gpu.process(photo,compare?Edit{}:edit)){
            gpu.clear();error=tr(L"Unable to create image surface",L"تعذّر إنشاء سطح الصورة");
        }
    }
    auto d=gpu.dc.Get();d->BeginDraw();d->Clear(C(bg));hits.clear();
    float W=float(gpu.w),H=float(gpu.h),D=dpi;
    bool compact=W/D<790;
    bool film=strip&&!full&&!files.empty()&&H/D>440;
    float top=full?0:48*D,bottom=full?H:H-46*D,base=bottom-(film?80*D:0);
    float side=panel&&!full?std::min(W*.5f,285*D):0;
    drawImage({ar?side:0,top,ar?W:W-side,base});
    if(side)drawSide({ar?0:W-side,top,ar?side:W,base});
    if(!full){
        if(film)drawStrip({0,base,W,bottom});
        fill({0,0,W,top},bar);fill({0,bottom,W,H},bar);
        auto box=[&](float l,float w,float y=7){return Rect{ar?W-(l+w)*D:l*D,y*D,ar?W-l*D:(l+w)*D,(y+34)*D};};
        chip(box(9,70),Open,tr(L"Open",L"فتح"),path.empty());
        chip(box(84,68),Folder,tr(L"Folder",L"مجلد"));
        chip(box(157,66),ToggleEdit,tr(L"Edit",L"تحرير"),panel==2);
        chip(box(228,36),Rotate,L"↻");
        chip(box(269,36),Info,L"ⓘ",panel==1);
        chip(box(W/D-54,44),More,L"•••");
        float right=W/D-60;
        if(photo&&photo->count>1){
            chip(box(right-35,33),PageNext,L"›");chip(box(right-136,33),PageBack,L"‹");
            chip(box(right-101,64),Play,photo->gif?(playing?L"Ⅱ":L"▶"):num(page+1)+L"/"+num(photo->count));
            right-=140;
        }
        if(right>320)label(box(312,right-316),name(path),fg,13,false,true);
        float y=bottom/D+6;
        chip(box(8,40,y),Strip,L"▥",strip);
        chip(box(53,40,y),Slides,slides?L"Ⅱ":L"▶",slides);
        auto end=[&](float pos,float w,int id,Str s){chip(box(W/D-pos,w,y),id,s);};
        end(48,40,Fullscreen,L"⛶");end(94,40,Plus,L"+");
        float pos=100;
        if(!compact){
            auto s=box(W/D-224,120,y);float mid=(s.top+s.bottom)/2;
            float k=std::clamp(logf(scale/.05f)/logf(320),0.f,1.f),x=s.left+k*width(s);
            fill({s.left,mid-D,s.right,mid+D},sub);fill({x-5*D,mid-7*D,x+5*D,mid+7*D},accent,5);
            hits.push_back({s,ZoomBar});pos=230;
        }
        end(pos+40,40,Minus,L"−");end(pos+116,70,Actual,num(int(roundf(scale*100)))+L"%");
        end(pos+178,56,Fit,tr(L"Fit",L"ملاءمة"));
        if(!files.empty()){
            Str text=num(index+1)+L" / "+num(int(files.size()));
            if(!compact&&photo)text+=L"     "+num(photo->w)+L" × "+num(photo->h);
            label(box(103,W/D-pos-292,y),text,sub,12,true);
        }
    }
    auto hr=d->EndDraw();
    if(FAILED(hr)||FAILED(gpu.swap->Present(1,0))){
        fonts.clear();gpu=Renderer{};
        if(gpu.init(win)){refresh=true;redraw();}
    }
}
}
