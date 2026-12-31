#pragma once
#include "image.h"
namespace lp {
Str input(HWND owner,const Str& title,Str value,bool ar);
Str pick(HWND owner,bool folder,const Str& start,bool ar);
enum class SaveResult{failed,saved,originalKept};
Str outputPath(const Str& source,const Str& type,bool replace);
SaveResult saveEdited(HWND owner,const Frame& image,const Str& source,const Str& dest,bool replace,bool keep,uint64_t modified);
bool recycle(HWND owner,const Str& file);
bool clipboard(HWND owner,const Str& path,const Picture& image);
bool printLocal(HWND owner,const Frame& image);
bool explore(const Str& path);
bool registerDefaultApp(HWND owner,const Str& currentPath,bool ar,bool silent=false);
}
