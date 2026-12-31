#pragma once
#include "render.h"
#include "jobs.h"
#include "tools.h"
#include "updater.h"
#include <shellapi.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <map>
#include <set>
namespace lp {
enum Action {
    Open=1,Folder,ToggleEdit,Rotate,Info,More,Prev,Next,Fit,Actual,Minus,Plus,Fullscreen,Strip,Slides,
    Play,PageBack,PageNext,SortName,SortDate,SortSize,SortArea,Rename,DeleteItem,Copy,CopyPath,Explorer,Wallpaper,Print,
    Language,Theme,FollowSystem,SetDefault,Gps,Save,Overwrite,Metadata,Undo,Redo,Compare,FlipX,FlipY,Resize,Reset,
    ZoomBar,SaveOptions,CancelEdit,InkSize,PauseIcon,CloseIcon,ChevronDown,LeftIcon,RightIcon,MoonIcon,
    CheckUpdates,AutoUpdates,UpdateNow,UpdateLater,
    TabCrop,TabAdjust,TabFilter,TabMarkup, Adjust=100,Ratio=150,Tool=170,Filter=190,Swatch=210,Thumb=1000
};
inline constexpr int filterCount=8;
inline constexpr unsigned penColors[]={0xec444b,0xff932f,0xffda37,0x32bc79,0x2589ff,0x9964ef,0xffffff,0x171717};
inline constexpr float aspects[]={0,1,16.f/9,9.f/16,4.f/3,1.5f,1.25f,1};
void setPreset(Edit& e,int preset);
struct Hit{Rect box;int id;};
inline bool inside(Rect r,Point p){return p.x>=r.left&&p.x<r.right&&p.y>=r.top&&p.y<r.bottom;}
inline float width(Rect r){return r.right-r.left;}
inline float height(Rect r){return r.bottom-r.top;}
inline Str num(int n){return std::to_wstring(n);}
struct Viewer {
    HWND win{};
    Renderer gpu;
    update::Updater updater;
    Worker primary,secondary;
    std::vector<Entry> files;
    std::map<Str,Picture> thumbs;
    std::set<Str> pending;
    std::vector<Hit> hits;
    Str path,folder,error;
    Picture photo,fitPhoto;
    SIZE monitorPixels()const;
    void withOriginal(Done next);
    void restoreFit();
    std::map<Str,Picture> neighbors;
    bool prefetched=false;
    void prefetch();
    unsigned page=0;
    int index=0,first=0,sort=0,hover=0,drag=0,tool=0,panel=0,theme=0;
    int tab=TabCrop,pressed=0,handle=0,inkColor=0;
    float inkWidth=5;
    bool watchLeave=false;
    Rect cropStart{},selection{};
    bool ar=PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_ARABIC,dark=true,hc=false;
    bool full=false,strip=true,slides=false,playing=false,busy=false,scanning=false,gps=false,keep=false,compare=false;
    bool refresh=false,shut=false,paused=false;
    float dpi=1,zoom=0,scale=1,panX=0,panY=0;
    Rect stage{},image{},slider{};
    Point down{},previous{};
    Stroke ink;
    WINDOWPLACEMENT saved{sizeof(WINDOWPLACEMENT)};
    Edit edit;
    std::deque<Edit> undo,redo;
    unsigned bg=0,bar=0,button=0,fg=0,sub=0,accent=0,edge=0,tint=0;
    std::map<int,Ptr<IDWriteTextFormat>> fonts;
    std::map<int,Ptr<ID2D1PathGeometry>> icons;
    Ptr<ID2D1StrokeStyle> roundPen;
    std::array<Ptr<ID2D1Bitmap>,filterCount> cards;
    Str tr(const wchar_t* en,const wchar_t* arabic)const{return ar?arabic:en;}
    int dir()const{return ar?-1:1;}
    void redraw(){InvalidateRect(win,nullptr,FALSE);}
    int ask(Str text,UINT flags=MB_OK){return MessageBoxW(win,text.c_str(),L"Local Photos",flags|(ar?MB_RTLREADING|MB_RIGHT:0));}
    void fail(){ask(tr(L"Operation unavailable for this local file.",L"تعذّر تنفيذ العملية على الملف المحلي."),MB_ICONWARNING);}
    void palette();
    void open(Str p);
    void scan();
    void load(unsigned part=0,bool animate=false);
    void move(int to);
    void schedule();
    void thumbnails(int count);
    void zoomTo(float z,Point center);
    void paint();
    void drawImage(Rect area);
    void drawStrip(Rect area);
    void drawSide(Rect area);
    void toolbar(Rect area);
    void updateBanner(Rect area);
    void applyUpdate();
    void footer(Rect area);
    void icon(Rect box,int id,unsigned color,float size=19);
    void line(Point a,Point b,unsigned color,float thickness=1);
    void ring(Rect r,unsigned color,float radius,float weight=1);
    void track(Rect bounds,int cmd,float value,float neutral=0);
    void filterCards();
    bool cropping()const{return panel==2&&tab==TabCrop&&!compare&&!full;}
    Rect cropRect()const;
    void drawCrop();
    void updateCrop(Point p);
    void commitCrop(Rect r);
    void chooseRatio(int id);
    int grip(Point p)const;
    void fill(Rect r,unsigned c,float radius=0);
    void label(Rect r,Str text,unsigned color,float size=13,bool leading=false,bool bold=false);
    void chip(Rect r,int cmd,Str text,bool active=false);
    void record();
    bool changed()const{return !undo.empty();}
    bool abandon();
    bool write(bool replace);
    void command(int id);
    void popup(int id);
    void toggleFull();
    void adjust(Point p);
    void mouseDown(Point p);
    void mouseMove(Point p);
    void mouseUp(Point p);
    void key(UINT code);
    LRESULT event(UINT msg,WPARAM a,LPARAM b);
};
}
