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
    bg=hc?rgb(COLOR_WINDOW):dark?0x141416:0xf1f2f5;
    bar=hc?bg:dark?0x202023:0xfcfcfd;
    button=hc?rgb(COLOR_HIGHLIGHT):dark?0x343439:0xeceef1;
    fg=hc?rgb(COLOR_WINDOWTEXT):dark?0xf6f6f7:0x1b1b1f;
    sub=hc?fg:dark?0xb5b6bf:0x62646f;
    edge=hc?fg:dark?0x3b3b40:0xdedfe4;
    accent=hc?rgb(COLOR_HIGHLIGHT):dark?0x79caff:0x0569b4;
    tint=hc?accent:dark?0x243b4e:0xe0f0ff;
    BOOL on=dark&&!hc;
    if(FAILED(DwmSetWindowAttribute(win,20,&on,sizeof on)))DwmSetWindowAttribute(win,19,&on,sizeof on);
    fonts.clear();redraw();
}
void Viewer::fill(Rect r,unsigned c,float radius){
    gpu.brush->SetColor(C(c));
    if(radius)gpu.dc->FillRoundedRectangle(D2D1::RoundedRect(r,radius*dpi,radius*dpi),gpu.brush.Get());
    else gpu.dc->FillRectangle(r,gpu.brush.Get());
}
void Viewer::line(Point a,Point b,unsigned c,float weight){
    gpu.brush->SetColor(C(c));gpu.dc->DrawLine(a,b,gpu.brush.Get(),weight);
}
void Viewer::ring(Rect r,unsigned c,float rad,float weight){
    gpu.brush->SetColor(C(c));
    gpu.dc->DrawRoundedRectangle(D2D1::RoundedRect(r,rad*dpi,rad*dpi),gpu.brush.Get(),weight);
}
void Viewer::label(Rect r,Str text,unsigned color,float size,bool leading,bool bold){
    if(text.empty()||width(r)<1)return;
    // Numeric measurements and Latin filenames must keep LTR ordering in RTL panels.
    bool rtl=ar&&std::any_of(text.begin(),text.end(),[](wchar_t c){return c>=0x0600&&c<=0x06ff;});
    auto& fmt=fonts[int(size*2)*4+int(bold)*2+int(rtl)];
    if(!fmt){
        if(FAILED(gpu.dw->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_SEMI_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
             DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size*dpi,rtl?L"ar":L"en-US",&fmt)))return;
        fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        fmt->SetReadingDirection(rtl?DWRITE_READING_DIRECTION_RIGHT_TO_LEFT:DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
        Ptr<IDWriteInlineObject> dots;
        if(SUCCEEDED(gpu.dw->CreateEllipsisTrimmingSign(fmt.Get(),&dots)))fmt->SetTrimming(&trim,dots.Get());
    }
    fmt->SetTextAlignment(!leading?DWRITE_TEXT_ALIGNMENT_CENTER:ar==rtl?DWRITE_TEXT_ALIGNMENT_LEADING:DWRITE_TEXT_ALIGNMENT_TRAILING);
    gpu.brush->SetColor(C(color));
    gpu.dc->DrawText(text.c_str(),UINT(text.size()),fmt.Get(),r,gpu.brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Viewer::chip(Rect r,int id,Str text,bool active){
    const bool disabled=(id==Undo&&undo.empty())||(id==Redo&&redo.empty())||
        ((id==Reset||id==Compare)&&!changed());
    if(!disabled)hits.push_back({r,id});
    bool hot=!disabled&&(hover==id||pressed==id);
    unsigned col=disabled?(hc?sub:dark?0x777880:0x95979c):active?accent:fg;
    if(hot||active){
        fill(r,pressed==id?edge:active?tint:button,6);
        if(hc)col=rgb(COLOR_HIGHLIGHTTEXT);
    }
    if(active&&id==Strip){
        float mid=(r.left+r.right)/2;
        fill({mid-7*dpi,r.bottom-2*dpi,mid+7*dpi,r.bottom},accent,1);
    }
    if(id==SaveOptions||id==UpdateNow||(!photo&&id==Open&&active)){
        fill(r,pressed==id?sub:accent,6);
        col=hc?rgb(COLOR_HIGHLIGHTTEXT):dark?0x102332:0xffffff;
    }
    if(text.empty()){
        int glyph=id;
        if(id==Theme&&!dark)glyph=MoonIcon;
        if((id==Play&&playing)||(id==Slides&&slides))glyph=PauseIcon;
        if(id==PageBack)glyph=ar?RightIcon:LeftIcon;
        if(id==PageNext)glyph=ar?LeftIcon:RightIcon;
        icon(r,glyph,col);return;
    }
    if(id==SaveOptions||id==ToggleEdit||id==Compare||id==Open||id==Folder){
        bool trailing=id==SaveOptions;
        Rect glyph=r;
        if(ar==trailing){glyph.right=glyph.left+33*dpi;r.left+=22*dpi;}
        else{glyph.left=glyph.right-33*dpi;r.right-=22*dpi;}
        icon(glyph,trailing?ChevronDown:id,col,trailing?14.f:17.f);
    }
    label(r,text,col,13,false,id==SaveOptions||active);
}
void Viewer::track(Rect r,int cmd,float v,float neutral){
    hits.push_back({r,cmd});
    float mid=roundf((r.top+r.bottom)*.5f);
    auto at=[&](float pos){return roundf(r.left+width(r)*(ar?1-pos:pos));};
    float x=at(std::clamp(v,0.f,1.f)),zero=at(neutral);
    float half=std::max(1.f,roundf(2.5f*dpi)/2);
    fill({r.left,mid-half,r.right,mid+half},hc?sub:dark?0x5d5e65:0xc6c8cd,1.25f);
    if(x!=zero)fill({std::min(x,zero),mid-half,std::max(x,zero),mid+half},accent,1.25f);
    float rad=8*dpi;
    auto ellipse=D2D1::Ellipse({x,mid},rad,rad);
    gpu.brush->SetColor(C(bar));gpu.dc->FillEllipse(ellipse,gpu.brush.Get());
    gpu.brush->SetColor(C(accent));gpu.dc->DrawEllipse(ellipse,gpu.brush.Get(),1);
    float dot=(drag==cmd?3: hover==cmd?6:4.5f)*dpi;
    gpu.dc->FillEllipse(D2D1::Ellipse({x,mid},dot,dot),gpu.brush.Get());
}
void Viewer::toolbar(Rect area){
    const float d=dpi,W=width(area)/d;
    auto box=[&](float x,float w){if(ar)x=W-x-w;return Rect{x*d,9*d,(x+w)*d,43*d};};
    auto divider=[&](float x){
        float k=roundf((ar?W-x:x)*d);fill({k,17*d,k+1,35*d},edge);
    };
    fill(area,bar);fill({0,area.bottom-1,area.right,area.bottom},edge);
    if(panel==2){
        chip(box(10,36),Undo,L"");chip(box(48,36),Redo,L"");divider(93);
        chip(box(102,82),Reset,tr(L"Reset",L"إعادة ضبط"));
        float w=W<680?44.f:132.f;
        chip(box((W-w)*.5f,w),Compare,W<680?L"":compare?tr(L"Show edits",L"عرض التعديلات"):tr(L"Compare",L"مقارنة"),compare);
        chip(box(W-224,72),CancelEdit,tr(L"Cancel",L"إلغاء"));
        chip(box(W-144,132),SaveOptions,tr(L"Save options",L"خيارات الحفظ"));
        return;
    }
    bool tight=W<790;
    chip(box(10,tight?38.f:83.f),Open,tight?L"":tr(L"Open",L"فتح"));
    float x=tight?50.f:96.f;
    chip(box(x,38),Folder,L"");divider(x+47);x+=58;
    chip(box(x,76),ToggleEdit,tr(L"Edit",L"تحرير"));x+=80;
    for(int id:{Rotate,DeleteItem,Copy,Print}){
        if(tight&&(id==Print||id==Copy))continue;
        chip(box(x,38),id,L"");x+=40;
    }
    if(photo&&photo->count>1){
        if(W>=940){
            x=(W-146)/2+60;
            chip(box(x,34),PageBack,L"");chip(box(x+108,34),PageNext,L"");
            chip(box(x+36,70),Play,photo->gif?L"":num(page+1)+L"/"+num(photo->count));
        }else if(photo->gif)chip(box(W-174,42),Play,L"");
        else{chip(box(W-207,35),PageBack,L"");chip(box(W-171,35),PageNext,L"");}
    }
    chip(box(W-132,38),Language,L"");chip(box(W-92,38),Theme,L"");chip(box(W-48,38),More,L"");
}
void Viewer::updateBanner(Rect area){
    using update::State;
    const float d=dpi,W=width(area)/d;
    auto box=[&](float x,float w){
        if(ar)x=W-x-w;
        return Rect{x*d,area.top+6*d,(x+w)*d,area.bottom-6*d};
    };
    fill(area,bar);fill({0,area.bottom-1,area.right,area.bottom},edge);
    Str text;
    bool retry=true;
    switch(updater.state){
    case State::Available:
        text=tr(L"New version available  ",L"يتوفر إصدار جديد  ")+updater.release.tag;retry=false;break;
    case State::Ready:text=tr(L"Verified. Ready to restart.",L"تم التحقق. جاهز لإعادة التشغيل.");retry=false;break;
    case State::Downloading:text=tr(L"Downloading…",L"جارٍ التنزيل…");break;
    case State::Verifying:text=tr(L"Verifying…",L"جارٍ التحقق…");break;
    case State::DownloadError:text=tr(L"Download failed.",L"تعذّر تنزيل التحديث.");break;
    case State::VerifyError:text=tr(L"Update failed verification.",L"فشل التحقق من التحديث.");break;
    case State::FolderError:text=tr(L"Use LocalPhotos.exe in a writable local folder.",L"ضع LocalPhotos.exe في مجلد محلي قابل للكتابة.");break;
    case State::InstallError:text=tr(L"Update failed. Original restored.",L"فشل التحديث. تمت استعادة النسخة الأصلية.");break;
    case State::RecoveryError:text=tr(L"Restore LocalPhotos.exe.old manually.",L"استعد LocalPhotos.exe.old يدويًا.");break;
    default:return;
    }
    bool progress=updater.state==State::Downloading||updater.state==State::Verifying;
    label(box(16,W-(progress?32:218)),text,fg,13,true,true);
    if(progress)return;
    if(updater.state!=State::RecoveryError)
        chip(box(W-194,106),UpdateNow,retry?tr(L"Retry",L"إعادة المحاولة"):L"Update Now",true);
    chip(box(W-82,70),UpdateLater,tr(L"Later",L"لاحقًا"));
}
void Viewer::footer(Rect area){
    const float d=dpi,W=width(area)/d;
    float y=area.top+7*d;
    auto box=[&](float x,float w){if(ar)x=W-x-w;return Rect{x*d,y,(x+w)*d,y+34*d};};
    fill(area,bar);fill({0,area.top,area.right,area.top+1},edge);
    float x=10;
    if(panel!=2){
        chip(box(x,38),Strip,L"",strip);x+=40;
        chip(box(x,38),Slides,L"",slides);x+=40;
        chip(box(x,38),Info,L"",panel==1);x+=50;
    }
    float k=W-48;chip(box(k,38),Fullscreen,L"");k-=49;
    chip(box(k,36),Plus,L"");k-=12;
    if(W>=790){
        float len=std::clamp(W*.135f,105.f,196.f);
        track(box(k-len,len),ZoomBar,std::clamp(logf(scale/.05f)/logf(320),0.f,1.f));
        k-=len+12;
    }
    k-=36;chip(box(k,36),Minus,L"");k-=72;
    chip(box(k,70),Actual,num(int(roundf(scale*100)))+L"%");k-=40;chip(box(k,38),Fit,L"");
    if(!files.empty()&&panel!=2){
        label(box(x,66),num(index+1)+L" / "+num(int(files.size())),sub,12);x+=76;
    }
    if(photo&&k-x>135&&!cropping()){
        auto sz=photo->reduced?SIZE{LONG(photo->sourceW),LONG(photo->sourceH)}:edit.size(*photo);
        label(box(x,130),num(sz.cx)+L" × "+num(sz.cy)+L" px",sub,12,true);
    }
}
static void drawThumbnail(ID2D1DeviceContext* dc,const Frame& t,Rect box,bool preview){
    Ptr<ID2D1Bitmap> b;
    auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    if(FAILED(dc->CreateBitmap({t.w,t.h},t.px.data(),t.w*4,props,&b)))return;
    float w=float(preview&&t.sourceW?t.sourceW:t.w),h=float(preview&&t.sourceH?t.sourceH:t.h);
    float k=std::min(width(box)/w,height(box)/h);
    if(preview)k=std::min(k,1.f);
    float x=roundf((box.left+box.right-k*w)/2),y=roundf((box.top+box.bottom-k*h)/2);
    dc->DrawBitmap(b.Get(),D2D1::RectF(x,y,x+k*w,y+k*h));
}
void Viewer::drawStrip(Rect r){
    fill(r,bar);float cell=69*dpi;
    int count=std::max(1,int(width(r)/cell));
    first=std::clamp(first,0,std::max(0,int(files.size())-count));
    int end=std::min(first+count,int(files.size()));
    float x=r.left+(width(r)-(end-first)*cell)/2;
    thumbnails(count);
    for(int j=first;j<end;j++,x+=cell){
        int i=ar?end-1-(j-first):j;
        float y=r.top+7*dpi;
        Rect box{x+3*dpi,y,x+cell-3*dpi,y+58*dpi};
        hits.push_back({box,Thumb+i});
        if(i==index||hover==Thumb+i){
            fill(box,i==index?tint:button,6);
            ring(box,i==index?accent:sub,6,i==index?1.75f*dpi:1);
        }
        auto it=thumbs.find(files[i].path);
        if(it==thumbs.end()||!it->second){label(box,num(i+1),sub);continue;}
        drawThumbnail(gpu.dc.Get(),*it->second,{box.left+4*dpi,box.top+4*dpi,box.right-4*dpi,box.bottom-4*dpi},false);
    }
}
void Viewer::drawImage(Rect area){
    stage=area;auto dc=gpu.dc.Get();
    if(!photo||!gpu.preview){
        if(error.empty()&&!busy&&!scanning){
            float x=(area.left+area.right)/2,y=(area.top+area.bottom)/2;
            icon({x-36*dpi,y-133*dpi,x+36*dpi,y-67*dpi},Open,accent,48);
            label({area.left,y-61*dpi,area.right,y-20*dpi},L"Local Photos",fg,26,false,true);
            label({area.left,y-18*dpi,area.right,y+18*dpi},tr(L"Drop a photo or folder here",L"أسقط صورة أو مجلدًا هنا"),sub,14);
            chip({x-143*dpi,y+36*dpi,x-5*dpi,y+76*dpi},Open,tr(L"Open photo",L"فتح صورة"),true);
            chip({x+5*dpi,y+36*dpi,x+143*dpi,y+76*dpi},Folder,tr(L"Open folder",L"فتح مجلد"));
        }else if(!error.empty())label(area,error,sub);
        else if(auto it=thumbs.find(path);busy&&it!=thumbs.end()&&it->second)
            drawThumbnail(dc,*it->second,area,true);
        return;
    }
    auto sz=gpu.preview->GetPixelSize();
    if(photo->reduced)sz={photo->sourceW,photo->sourceH};
    float pad=cropping()?44*dpi:0.f;
    scale=zoom?zoom:std::min({1.f,(width(area)-pad)/sz.width,(height(area)-pad)/sz.height});
    float W=scale*sz.width,H=scale*sz.height;
    float maxX=std::max(0.f,(W-width(area))/2),maxY=std::max(0.f,(H-height(area))/2);
    panX=std::clamp(panX,-maxX,maxX);panY=std::clamp(panY,-maxY,maxY);
    float x=roundf((area.left+area.right-W)/2+panX),y=roundf((area.top+area.bottom-H)/2+panY);
    image={x,y,x+W,y+H};
    dc->PushAxisAlignedClip(area,D2D1_ANTIALIAS_MODE_ALIASED);
    dc->DrawBitmap(gpu.preview.Get(),image,1,scale==1?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    if(drag==-2)gpu.stroke(ink,x,y,W,H);
    if(cropping())drawCrop();
    if(compare&&panel==2){
        Rect r{(area.left+area.right)/2-48*dpi,area.top+14*dpi,(area.left+area.right)/2+48*dpi,area.top+44*dpi};
        fill(r,bar,16);label(r,tr(L"Before",L"قبل"),fg,13,false,true);
    }
    dc->PopAxisAlignedClip();
    if(!full&&panel!=2&&files.size()>1){
        for(int side:{-1,1}){
            int id=side*dir()>0?Next:Prev;
            if(id==Prev?index<=0:index+1>=int(files.size()))continue;
            float mid=(area.top+area.bottom)/2,cx=side<0?area.left+32*dpi:area.right-32*dpi;
            float radius=18*dpi;
            Rect r{cx-radius,mid-radius,cx+radius,mid+radius};
            hits.push_back({r,id});
            auto circle=D2D1::Ellipse({cx,mid},radius,radius);
            gpu.brush->SetColor(C(bar,hc?1.f:pressed==id?.97f:hover==id?.89f:.60f));
            dc->FillEllipse(circle,gpu.brush.Get());
            gpu.brush->SetColor(C(sub,.28f));dc->DrawEllipse(circle,gpu.brush.Get(),1);
            icon(r,side<0?LeftIcon:RightIcon,fg,17);
        }
    }
}
void Viewer::paint(){
    if(!gpu.screen)return;
    if(refresh&&photo){
        refresh=false;
        if(panel==2&&tab==TabFilter&&!cards[0])filterCards();
        Edit uncropped;
        if(cropping()){
            uncropped=edit;uncropped.crop={0,0,1,1};
            // Marks are stored in output-space coordinates.
            if(!edit.marks.empty()){
                auto c=cropRect();
                if(width(image)>0&&height(image)>0)for(auto& mark:uncropped.marks){
                    for(auto& p:mark.points){
                        p.x=(c.left-image.left+width(c)*p.x)/width(image);
                        p.y=(c.top-image.top+height(c)*p.y)/height(image);
                    }
                }
            }
            uncropped.width=uncropped.height=0;
        }
        if(!gpu.process(photo,compare||cropping()?uncropped:edit)){
            gpu.clear();error=tr(L"Unable to create image surface",L"تعذّر إنشاء سطح الصورة");
        }
    }
    auto d=gpu.dc.Get();d->BeginDraw();d->Clear(C(bg));hits.clear();
    float W=float(gpu.w),H=float(gpu.h),D=dpi;
    bool film=panel!=2&&strip&&!full&&!files.empty()&&H/D>440;
    // Keep the editor's crop coordinates and full-height side panel stable.
    bool banner=!full&&panel!=2&&updater.state!=update::State::Hidden;
    float top=full?0:(banner?96:52)*D,bottom=full?H:H-48*D,base=bottom-(film?72*D:0);
    float side=panel&&!full?std::min(W*.53f,332*D):0;
    drawImage({ar?side:0,top,ar?W:W-side,base});
    if(!full){
        if(side){
            drawSide({ar?0:W-side,top,ar?side:W,bottom});
            float separator=roundf(ar?side:W-side);fill({separator,top,separator+1,bottom},edge);
        }
        if(film)drawStrip({ar?side:0,base,ar?W:W-side,bottom});
        toolbar({0,0,W,52*D});
        if(banner)updateBanner({0,52*D,W,top});
        footer({0,bottom,W,H});
    }
    prefetch();
    auto hr=d->EndDraw();
    if(FAILED(hr)||FAILED(gpu.swap->Present(1,0))){
        fonts.clear();icons.clear();roundPen.Reset();cards={};
        gpu=Renderer{};
        if(gpu.init(win)){refresh=true;redraw();}
    }
}
}
