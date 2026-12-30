#include "viewer.h"
namespace lp {
void Viewer::record(){
    if(undo.size()>=32)undo.pop_front();
    undo.push_back(edit);redo.clear();compare=false;playing=slides=false;schedule();refresh=true;redraw();
}
bool Viewer::abandon(){
    if(!changed())return true;
    int a=ask(tr(L"Save a copy before leaving? No discards changes.",L"حفظ نسخة قبل المغادرة؟ «لا» تتجاهل التعديلات."),MB_YESNOCANCEL|MB_ICONQUESTION);
    return a==IDNO||(a==IDYES&&write(false));
}
bool Viewer::write(bool replace){
    if(!photo||!local(path))return false;
    auto t=ext(path);bool jpg=t==L"jpg"||t==L"jpeg";
    Str target=path;
    if(replace){
        if(photo->count!=1||(!jpg&&t!=L"png")){fail();return false;}
        if(ask(tr(L"Permanently replace the original file?",L"استبدال الملف الأصلي نهائيًا؟")+L"\n"+path,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return false;
    }else{
        int choice=ask(tr(L"Save as PNG? Choose No for JPEG on white.",L"حفظ بصيغة PNG؟ اختر «لا» لصيغة JPEG بخلفية بيضاء."),MB_YESNOCANCEL);
        if(choice==IDCANCEL)return false;
        jpg=choice==IDNO;
        Str stem=path.substr(0,path.find_last_of(L'.'))+L"-edited";
        int n=1;
        do{target=stem+(n==1?Str{}:L"-"+num(n))+(jpg?L".jpg":L".png");++n;}
        while(n<10000&&GetFileAttributesW(target.c_str())!=INVALID_FILE_ATTRIBUTES);
    }
    if(keep&&(!jpg||(t!=L"jpg"&&t!=L"jpeg"))){
        ask(tr(L"Keeping EXIF requires JPEG to JPEG. Disable EXIF to remove it.",L"الاحتفاظ ببيانات EXIF متاح من JPEG إلى JPEG. ألغِ الخيار لإزالتها."));return false;
    }
    if(!gpu.process(photo,edit)){fail();return false;}
    auto im=gpu.readback();refresh=true;redraw();
    if(!im||!save(*im,path,target,replace,keep)){fail();return false;}
    if(replace){
        last.reset();thumbs.erase(path);undo.clear();redo.clear();load();scan();
    }else{ask(tr(L"Saved a new copy",L"حُفظت نسخة جديدة")+L"\n"+target);scan();}
    return true;
}
void Viewer::popup(int id){
    HMENU menu=CreatePopupMenu();
    auto add=[&](int cmd,Str title,bool checked=false){AppendMenuW(menu,MF_STRING|(checked?MF_CHECKED:0),cmd,title.c_str());};
    auto sep=[&]{AppendMenuW(menu,MF_SEPARATOR,0,nullptr);};
    if(id==More){
        add(SortName,tr(L"Name",L"الاسم"),sort==0);add(SortDate,tr(L"Newest first",L"الأحدث أولًا"),sort==1);
        add(SortSize,tr(L"File size",L"حجم الملف"),sort==2);add(SortArea,tr(L"Pixel count",L"عدد البكسلات"),sort==3);sep();
        add(Rename,tr(L"Rename    F2",L"تغيير الاسم    F2"));add(DeleteItem,tr(L"Recycle    Del",L"سلة المحذوفات    Del"));
        add(Copy,tr(L"Copy image    Ctrl+C",L"نسخ الصورة    Ctrl+C"));add(CopyPath,tr(L"Copy path",L"نسخ المسار"));
        add(Explorer,tr(L"Show in Explorer",L"عرض في المستكشف"));add(Wallpaper,tr(L"Set as wallpaper",L"تعيين كخلفية"));
        add(Print,tr(L"Print locally    Ctrl+P",L"طباعة محلية    Ctrl+P"));sep();
        add(Save,tr(L"Save copy    Ctrl+Shift+S",L"حفظ نسخة    Ctrl+Shift+S"));
        add(Fullscreen,tr(L"Full screen    F11",L"ملء الشاشة    F11"));
        add(Theme,theme==0?tr(L"Theme: system",L"السمة: النظام"):theme==1?tr(L"Theme: dark",L"السمة: داكنة"):tr(L"Theme: light",L"السمة: فاتحة"));
        add(Language,ar?L"English":L"العربية");
    }else if(id==Crop){
        int k=Ratio;for(auto text:{tr(L"Free",L"حر"),tr(L"Original",L"الأصلي"),Str(L"16:9"),Str(L"9:16"),Str(L"4:3"),Str(L"3:2"),Str(L"5:4"),Str(L"1:1")})add(k++,text);
    }else if(id==Markup){
        add(Tool,tr(L"Pan",L"تحريك"));add(Tool+1,tr(L"Pen",L"قلم"));add(Tool+2,tr(L"Highlighter",L"مبرز"));
        add(Tool+3,tr(L"Rectangle",L"مستطيل"));add(Tool+4,tr(L"Arrow",L"سهم"));add(Tool+5,tr(L"Ellipse",L"بيضاوي"));
        add(Tool+6,tr(L"Erase stroke",L"مسح رسمة"));
    }else{
        add(Filter,tr(L"Natural",L"طبيعي"));add(Filter+1,tr(L"Noir",L"أبيض وأسود"));add(Filter+2,tr(L"Warm",L"دافئ"));
        add(Filter+3,tr(L"Cool",L"بارد"));add(Filter+4,tr(L"Vivid",L"زاهٍ"));
    }
    POINT p;GetCursorPos(&p);
    int k=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|(ar?TPM_LAYOUTRTL:0),p.x,p.y,0,win,nullptr);
    DestroyMenu(menu);
    if(k)command(k);
}
void Viewer::toggleFull(){
    full=!full;
    if(full){
        GetWindowPlacement(win,&saved);
        MONITORINFO m{sizeof m};GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&m);
        auto r=m.rcMonitor;SetWindowLongPtrW(win,GWL_STYLE,WS_POPUP|WS_VISIBLE);
        SetWindowPos(win,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
    }else{
        SetWindowLongPtrW(win,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
        SetWindowPlacement(win,&saved);SetWindowPos(win,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    redraw();
}
void Viewer::command(int id){
    Point mid{(stage.left+stage.right)/2,(stage.top+stage.bottom)/2};
    if(id>=Thumb){move(id-Thumb);return;}
    if(id>=SortName&&id<=SortArea){sort=id-SortName;scan();return;}
    switch(id){
    case Open:case Folder:{
        auto p=input(win,id==Open?tr(L"Open photo",L"فتح صورة"):tr(L"Open folder",L"فتح مجلد"),folder,ar,id==Open?1:2);
        if(!p.empty())open(p);
        return;
    }
    case More:popup(id);return;
    case Theme:theme=(theme+1)%3;palette();return;
    case Language:ar=!ar;palette();return;
    case Fullscreen:toggleFull();return;
    case Strip:strip=!strip;redraw();return;
    case Slides:
        if(files.size()>1&&!changed()){slides=!slides;schedule();redraw();}
        return;
    case Prev:move(index-1);return;
    case Next:move(index+1);return;
    default:break;
    }
    if(!photo||busy)return;
    if(id>=Tool&&id<=Tool+6){tool=id-Tool;compare=false;refresh=true;redraw();return;}
    if(id>=Ratio&&id<Ratio+8){
        float ratios[]={0,float(photo->w)/photo->h,16.f/9,9.f/16,4.f/3,1.5f,1.25f,1};
        tool=-1;ratio=ratios[id-Ratio];compare=false;refresh=true;redraw();return;
    }
    if(id>=Filter&&id<=Filter+4){
        record();std::fill_n(edit.values.begin(),10,0.f);
        switch(id-Filter){
        case 1:edit.values[5]=-1;edit.values[2]=.2f;break;
        case 2:edit.values[6]=.55f;edit.values[0]=.1f;break;
        case 3:edit.values[6]=-.45f;edit.values[2]=.12f;break;
        case 4:edit.values[5]=.48f;edit.values[2]=.18f;edit.values[8]=.1f;break;
        }return;
    }
    switch(id){
    case ToggleEdit:case Info:
        panel=panel==(id==Info?1:2)?0:(id==Info?1:2);tool=0;compare=false;refresh=true;
        if(panel==2){slides=false;playing=false;schedule();}break;
    case Gps:gps=!gps;break;
    case Actual:zoomTo(1,mid);break;
    case Fit:zoomTo(0,mid);break;
    case Plus:case Minus:zoomTo(scale*(id==Plus?1.25f:.8f),mid);break;
    case PageBack:case PageNext:
        if(photo->count>1&&abandon()){playing=false;load((page+(id==PageBack?photo->count-1:1))%photo->count,true);undo.clear();redo.clear();edit={};}
        break;
    case Play:if(photo->gif&&photo->count>1&&!changed()){playing=!playing;schedule();}break;
    case Copy:case CopyPath:case Print:{
        auto p=id==CopyPath?Picture{}:gpu.readback();
        if(id==Print){
            if(!p||!printLocal(win,*p))ask(tr(L"No local USB/LPT printer selected.",L"لم يتم اختيار طابعة USB أو LPT محلية."));
        }else if((id==Copy&&!p)||!clipboard(win,path,p))fail();
        break;
    }
    case Explorer:if(!explore(path))fail();break;
    case Wallpaper:
        if(local(path)&&ask(tr(L"Set the original as desktop wallpaper?",L"تعيين الأصل كخلفية سطح المكتب؟"),MB_YESNO)==IDYES&&
           !SystemParametersInfoW(SPI_SETDESKWALLPAPER,0,path.data(),SPIF_UPDATEINIFILE|SPIF_SENDCHANGE))fail();
        break;
    case DeleteItem:{
        if(!abandon()||ask(tr(L"Move this file to the Recycle Bin?",L"نقل الملف إلى سلة المحذوفات؟")+L"\n"+name(path),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)break;
        if(!recycle(win,path)){fail();break;}
        thumbs.erase(path);last.reset();path.clear();photo.reset();gpu.clear();undo.clear();redo.clear();primary.cancel();scan();break;
    }
    case Rename:{
        if(!abandon())break;
        auto s=input(win,tr(L"Rename",L"تغيير الاسم"),name(path),ar);
        if(s.empty()||s==name(path))break;
        auto dest=join(folder,s);
        if(!validName(s)||ext(s)!=ext(path)||!local(path)||!local(folder,true)||!MoveFileW(path.c_str(),dest.c_str())){fail();break;}
        undo.clear();redo.clear();open(dest);break;
    }
    case Metadata:keep=!keep;break;
    case Save:case Overwrite:write(id==Overwrite);break;
    case Rotate:record();edit.angle=(edit.angle+1)%4;std::swap(edit.width,edit.height);zoom=0;break;
    case FlipX:record();edit.flipX=!edit.flipX;break;
    case FlipY:record();edit.flipY=!edit.flipY;break;
    case Resize:{
        SIZE s=edit.size(*photo);
        auto str=input(win,tr(L"Width x height",L"العرض × الارتفاع"),num(s.cx)+L" x "+num(s.cy),ar);
        if(str.empty())break;
        unsigned x=0,y=0;
        if(swscanf_s(str.c_str(),L"%u x %u",&x,&y)!=2||!x||!y||x>16384||y>16384||uint64_t(x)*y>100000000){fail();break;}
        record();edit.width=x;edit.height=y;zoom=0;break;
    }
    case Markup:case Presets:case Crop:popup(id);break;
    case Reset:record();edit={};tool=0;zoom=0;break;
    case Compare:compare=!compare;refresh=true;tool=0;break;
    case Undo:case Redo:{
        auto& from=id==Undo?undo:redo;auto& to=id==Undo?redo:undo;
        if(!from.empty()){to.push_back(std::move(edit));edit=std::move(from.back());from.pop_back();refresh=true;compare=false;}
        break;
    }
    }
    redraw();
}
}
