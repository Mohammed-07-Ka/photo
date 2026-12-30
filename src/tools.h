#pragma once
#include "image.h"
namespace lp {
Str input(HWND owner,const Str& title,Str value,bool ar,int browse=0);
bool recycle(HWND owner,const Str& file);
bool clipboard(HWND owner,const Str& path,const Picture& image);
bool printLocal(HWND owner,const Frame& image);
bool explore(const Str& path);
}
