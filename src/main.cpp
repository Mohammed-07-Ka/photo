#include "viewer.h"
using namespace lp;
int smoke(HWND,bool);
int viewerTest(Viewer&);
namespace lp {
void Viewer::adjust(Point p){
    float k=std::clamp((p.x-slider.left)/width(slider),0.f,1.f);
    if(ar)k=1-k;
    if(drag==InkSize){inkWidth=roundf(1+19*k);redraw();}
    else if(drag==ZoomBar)zoomTo(.05f*powf(320.f,k),{(stage.left+stage.right)/2,(stage.top+stage.bottom)/2});
    else{
        int i=drag-Adjust;
        if(i<10)edit.preset=-1;
        edit.values[i]=i==8||i==9?k:2*k-1;
        refresh=true;redraw();
    }
}
static Point relative(Point p,Rect r){
    return {std::clamp((p.x-r.left)/width(r),0.f,1.f),std::clamp((p.y-r.top)/height(r),0.f,1.f)};
}
void Viewer::mouseDown(Point p){
    for(auto hit:hits)if(inside(hit.box,p)){
        SetCapture(win);
        if((hit.id>=Adjust&&hit.id<Adjust+11)||hit.id==ZoomBar||hit.id==InkSize){
            drag=hit.id;slider=hit.box;if(drag>=Adjust)record();adjust(p);
        }else{pressed=hit.id;redraw();}
        return;
    }
    if(!photo||!gpu.preview||!inside(stage,p))return;
    down=previous=p;
    if(cropping()){
        handle=grip(p);selection=cropStart=cropRect();
        if(handle&&!(GetKeyState(VK_SHIFT)&0x8000)){drag=-3;SetCapture(win);redraw();return;}
    }
    if(!inside(image,p))return;
    if(!compare&&tool==6){
        auto q=relative(p,image);
        float best=24*dpi;int chosen=-1;
        for(int i=0;i<int(edit.marks.size());i++){
            auto& mark=edit.marks[i];
            for(auto a:mark.points){
                float dist=hypotf((q.x-a.x)*width(image),(q.y-a.y)*height(image));
                if(dist<=best){best=dist;chosen=i;}
            }
        }
        if(chosen>=0){record();edit.marks.erase(edit.marks.begin()+chosen);}
        return;
    }
    drag=tool&&!compare&&!(GetKeyState(VK_SHIFT)&0x8000)?-2:-1;
    if(drag==-2)ink={tool,{relative(p,image)},penColors[inkColor],inkWidth};
    SetCapture(win);
}
void Viewer::mouseMove(Point p){
    if(!drag){
        int current=0;for(auto& hit:hits)if(inside(hit.box,p))current=hit.id;
        if(hover!=current){hover=current;redraw();}
        auto cursor=current?IDC_HAND:tool&&!compare&&inside(stage,p)?IDC_CROSS:IDC_ARROW;
        if(!current)switch(grip(p)){
        case 1:case 2:cursor=IDC_SIZEWE;break;
        case 4:case 8:cursor=IDC_SIZENS;break;
        case 5:case 10:cursor=IDC_SIZENWSE;break;
        case 6:case 9:cursor=IDC_SIZENESW;break;
        case 16:cursor=IDC_SIZEALL;break;
        }
        SetCursor(LoadCursorW(nullptr,cursor));return;
    }
    if(drag>0){adjust(p);return;}
    if(drag==-1){panX+=p.x-previous.x;panY+=p.y-previous.y;}
    if(drag==-2&&ink.points.size()<20000)ink.points.push_back(relative(p,image));
    if(drag==-3)updateCrop(p);
    previous=p;redraw();
}
void Viewer::mouseUp(Point p){
    if(pressed){
        int id=pressed;pressed=0;ReleaseCapture();redraw();
        for(auto hit:hits)if(hit.id==id&&inside(hit.box,p)){hover=0;command(id);return;}
        return;
    }
    if(!drag)return;
    int d=drag;mouseMove(p);drag=0;ReleaseCapture();
    if(d==-2){record();edit.marks.push_back(std::move(ink));}
    if(d==-3&&photo){
        if(fabsf(selection.left-cropStart.left)>.25f||fabsf(selection.right-cropStart.right)>.25f||
           fabsf(selection.top-cropStart.top)>.25f||fabsf(selection.bottom-cropStart.bottom)>.25f){
            record();commitCrop(selection);
        }
    }
    redraw();
}
void Viewer::key(UINT c){
    if(drag||pressed){
        if(c==VK_ESCAPE){pressed=drag=0;ReleaseCapture();redraw();}
        return;
    }
    if(panel==2&&(c==VK_HOME||c==VK_END||c==VK_LEFT||c==VK_RIGHT||c==VK_DELETE||c==VK_F2))return;
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(ctrl){
        switch(c){
        case 'O':command(Open);break;case 'E':command(ToggleEdit);break;case 'C':command(GetKeyState(VK_SHIFT)<0?CopyPath:Copy);break;
        case 'P':command(Print);break;case 'S':command(Save);break;case 'Z':command(Undo);break;case 'Y':command(Redo);break;
        }
        return;
    }
    switch(c){
    case VK_F11:command(Fullscreen);break;
    case VK_F2:command(Rename);break;case VK_DELETE:command(DeleteItem);break;
    case VK_HOME:move(0);break;case VK_END:move(int(files.size())-1);break;
    case VK_LEFT:move(index-dir());break;case VK_RIGHT:move(index+dir());break;
    case VK_PRIOR:command(Prev);break;case VK_NEXT:command(Next);break;
    case VK_OEM_PLUS:case VK_ADD:command(Plus);break;
    case VK_OEM_MINUS:case VK_SUBTRACT:command(Minus);break;
    case '0':command(Fit);break;case '1':command(Actual);break;
    case 'F':command(Strip);break;case 'I':command(Info);break;case 'R':command(Rotate);break;
    case VK_SPACE:command(photo&&photo->gif?Play:Slides);break;
    case VK_ESCAPE:
        if(slides)command(Slides);else if(full)toggleFull();else if(panel==2)command(CancelEdit);else if(panel)command(CloseIcon);
        redraw();break;
    case VK_TAB:{
        int n=int(hits.size());if(!n)break;
        int i=0;while(i<n&&hits[i].id!=hover)i++;
        i=(i==n?0:(i+n+(GetKeyState(VK_SHIFT)<0?-1:1))%n);
        hover=hits[i].id;redraw();break;
    }
    case VK_RETURN:if(hover&&hover!=InkSize&&hover!=ZoomBar&&(hover<Adjust||hover>=Ratio))command(hover);else if(!photo)command(Open);break;
    case VK_APPS:command(More);break;
    }
}
LRESULT Viewer::event(UINT m,WPARAM a,LPARAM b){
    Point p{float(GET_X_LPARAM(b)),float(GET_Y_LPARAM(b))};
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_GETMINMAXINFO:((MINMAXINFO*)b)->ptMinTrackSize={LONG(570*dpi),LONG(510*dpi)};return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps{};BeginPaint(win,&ps);
        if(!IsIconic(win))paint();EndPaint(win,&ps);return 0;
    }
    case WM_SIZE:
        if(!gpu.dc)return 0;
        if(a==SIZE_MINIMIZED){cards={};gpu.trim();refresh=true;}
        else if(!gpu.resize(LOWORD(b),HIWORD(b))){gpu=Renderer{};gpu.init(win);fonts.clear();icons.clear();roundPen.Reset();cards={};refresh=true;}
        schedule();redraw();return 0;
    case WM_DPICHANGED:{
        dpi=float(HIWORD(a))/96;fonts.clear();auto r=(RECT*)b;
        SetWindowPos(win,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);return 0;
    }
    case WM_SETTINGCHANGE:case WM_THEMECHANGED:palette();return 0;
    case WM_MOUSEMOVE:
        if(!watchLeave){
            TRACKMOUSEEVENT t{sizeof t,TME_LEAVE,win,0};watchLeave=TrackMouseEvent(&t)!=FALSE;
        }
        mouseMove(p);return 0;
    case WM_MOUSELEAVE:watchLeave=false;if(hover){hover=0;redraw();}return 0;
    case WM_LBUTTONDOWN:mouseDown(p);return 0;
    case WM_LBUTTONUP:mouseUp(p);return 0;
    case WM_CAPTURECHANGED:if(drag||pressed){drag=pressed=0;redraw();}return 0;
    case WM_LBUTTONDBLCLK:if(inside(stage,p)&&!tool&&!cropping()&&!hover)zoomTo(zoom==1?0.f:1.f,p);else mouseDown(p);return 0;
    case WM_CONTEXTMENU:command(More);return 0;
    case WM_MOUSEWHEEL:{
        POINT pos{LONG(p.x),LONG(p.y)};ScreenToClient(win,&pos);p={float(pos.x),float(pos.y)};
        int delta=GET_WHEEL_DELTA_WPARAM(a);
        if(panel!=2&&!full&&strip&&p.y>=stage.bottom&&p.y<gpu.h-48*dpi){
            first=std::max(0,first-(delta>0?2:-2));redraw();
        }else if(inside(stage,p))zoomTo(scale*powf(1.25f,float(delta)/120.f),p);
        return 0;
    }
    case WM_KEYDOWN:key(UINT(a));return 0;
    case WM_DROPFILES:{
        auto drop=(HDROP)a;wchar_t file[MAX_PATH]{};
        if(DragQueryFileW(drop,0,nullptr,0)<MAX_PATH&&DragQueryFileW(drop,0,file,MAX_PATH))open(file);
        DragFinish(drop);return 0;
    }
    case WM_ENABLE:paused=!a;schedule();return 0;
    case WM_TIMER:
        KillTimer(win,a);
        if(!busy&&!paused&&a==1&&playing&&photo&&photo->count>1)load((page+1)%photo->count,true);
        if(!busy&&!paused&&a==2&&slides&&files.size()>1)move((index+1)%int(files.size()));
        return 0;
    case ready:{
        if(!shut){primary.deliver();secondary.deliver();}return 0;
    }
    case update::message:{
        if(shut)return 0;
        using update::State;
        auto result=updater.complete(State(a));
        if(result==State::Hidden)return 0;
        if(result==State::Current)ask(tr(L"No direct update available.",L"لا يوجد تحديث مباشر متاح."));
        if(result==State::CheckError)ask(tr(L"Could not check for updates.",L"تعذّر التحقق من التحديثات."),MB_ICONWARNING);
        // The user may have started editing or opened a dialog during the download.
        if(result==State::Ready&&!busy&&!paused&&!drag&&!pressed&&!changed()&&panel!=2&&!full)applyUpdate();
        else redraw();
        return 0;
    }
    case WM_CLOSE:if(abandon())DestroyWindow(win);return 0;
    case WM_DESTROY:{
        shut=true;schedule();updater.stop();primary.stop();secondary.stop();
        PostQuitMessage(0);return 0;
    }
    }
    return DefWindowProcW(win,m,a,b);
}
}
static LRESULT CALLBACK windowProc(HWND w,UINT msg,WPARAM a,LPARAM b){
    if(msg==WM_NCCREATE){
        auto v=(Viewer*)((CREATESTRUCTW*)b)->lpCreateParams;
        v->win=w;SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)v);
    }
    auto view=(Viewer*)GetWindowLongPtrW(w,GWLP_USERDATA);
    return view?view->event(msg,a,b):DefWindowProcW(w,msg,a,b);
}
static int run(HINSTANCE inst,int show){
    // Shell launchers may quote switches or leave trailing whitespace.
    int count=0;auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)return 1;
    Str arg=count>1?args[1]:L"";
    LocalFree(args);
    Viewer v;
    WNDCLASSEXW wc{sizeof wc};wc.hInstance=inst;wc.lpfnWndProc=windowProc;wc.style=CS_DBLCLKS;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(101));wc.lpszClassName=L"LocalPhotosWindow";
    if(!RegisterClassExW(&wc))return 1;
    RECT r{};SystemParametersInfoW(SPI_GETWORKAREA,0,&r,0);v.dpi=GetDpiForSystem()/96.f;
    int W=std::min(int(1160*v.dpi),int(r.right-r.left)),H=std::min(int(640*v.dpi),int(r.bottom-r.top));
    auto hwnd=CreateWindowExW(0,wc.lpszClassName,L"Local Photos",WS_OVERLAPPEDWINDOW,
        (r.left+r.right-W)/2,(r.top+r.bottom-H)/2,W,H,nullptr,nullptr,inst,&v);
    if(!hwnd)return 2;
    if(arg==L"--test-warp"||arg==L"--test-hardware"){
        int code=smoke(hwnd,arg==L"--test-warp");DestroyWindow(hwnd);return code;
    }
    const bool testWarpView=arg==L"--test-view-warp";
    if(!v.gpu.init(hwnd,testWarpView)){v.gpu=Renderer{};if(!v.gpu.init(hwnd,true))return 3;}
    if(testWarpView||arg==L"--test-view"){
        int code=viewerTest(v);DestroyWindow(hwnd);return code;
    }
    update::cleanup();
    v.primary.start(hwnd);v.secondary.start(hwnd);v.palette();DragAcceptFiles(hwnd,TRUE);
    registerDefaultApp(hwnd,L"",v.ar,true);
    ShowWindow(hwnd,show);UpdateWindow(hwnd);
    if(!arg.empty())v.open(arg);
    v.updater.startup(hwnd);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return int(msg.wParam);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR,int show){
    if(FAILED(OleInitialize(nullptr)))return 4;
    int result=run(inst,show);OleUninitialize();return result;
}
