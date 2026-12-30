#pragma once
#include "render.h"
#include "jobs.h"
#include "tools.h"
#include <shellapi.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <map>
#include <set>
namespace lp {
enum Action {
    Open=1,Folder,ToggleEdit,Rotate,Info,More,Prev,Next,Fit,Actual,Minus,Plus,Fullscreen,Strip,Slides,
    Play,PageBack,PageNext,SortName,SortDate,SortSize,SortArea,Rename,DeleteItem,Copy,CopyPath,Explorer,Wallpaper,Print,
    Language,Theme,Gps,Save,Overwrite,Metadata,Undo,Redo,Compare,FlipX,FlipY,Resize,Crop,Markup,Presets,Reset,
    ZoomBar, Adjust=100,Ratio=150,Tool=170,Filter=190,Thumb=1000
};
struct Hit{Rect box;int id;};
inline bool inside(Rect r,Point p){return p.x>=r.left&&p.x<r.right&&p.y>=r.top&&p.y<r.bottom;}
inline float width(Rect r){return r.right-r.left;}
inline float height(Rect r){return r.bottom-r.top;}
inline Str num(int n){return std::to_wstring(n);}
struct Viewer {
    HWND win{};
    Renderer gpu;
    Worker primary,secondary;
    std::vector<Entry> files;
    std::map<Str,Picture> thumbs;
    std::set<Str> pending;
    std::vector<Hit> hits;
    Str path,folder,error;
    Picture photo,last;
    Str lastPath;
    unsigned page=0;
    int index=0,first=0,sort=0,hover=0,drag=0,tool=0,panel=0,theme=0;
    bool ar=PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_ARABIC,dark=true,hc=false;
    bool full=false,strip=true,slides=false,playing=false,busy=false,scanning=false,gps=false,keep=false,compare=false;
    bool refresh=false,shut=false,paused=false;
    float dpi=1,zoom=0,scale=1,panX=0,panY=0,ratio=0;
    Rect stage{},image{},slider{};
    Point down{},previous{};
    Stroke ink;
    WINDOWPLACEMENT saved{sizeof(WINDOWPLACEMENT)};
    Edit edit;
    std::deque<Edit> undo,redo;
    unsigned bg=0,bar=0,button=0,fg=0,sub=0,accent=0;
    std::map<int,Ptr<IDWriteTextFormat>> fonts;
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
