#include <objbase.h>
#include "local.h"
#include "image.h"
#include <cstdio>
using namespace lp;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"Failed at %d: %s\n",__LINE__,#x);return 1;}}while(false)
int wmain(){
    for(auto bad:{L"\\\\host\\share",L"//host/share",L"\\\\?\\C:\\test",L"https://host",L"C:\\..\\test",L"C:\\file:stream",L"..\\file"})
        CHECK(!local(bad));
    for(auto n:{L".",L"nul.jpg",L"CON",L"COM1.foo",L"AUX ",L"abc\\foo",L"test:123",L"a."})CHECK(!validName(n));
    CHECK(supported(L"صورة.JpG")&&!supported(L"a.svg"));
    CHECK(parent(L"C:\\img.png")==L"C:\\");
    wchar_t path[MAX_PATH]{}; GetModuleFileNameW(nullptr,path,MAX_PATH);
    CHECK(readFile(path));
    Frame data;
    CHECK(!data.allocate(0,1)&&!data.allocate(16000,16000));
    const unsigned char q[]={113,111,105,102,0,0,0,2,0,0,0,1,3,0,254,255,0,0,192,0,0,0,0,0,0,0,1};
    CHECK(rawDecode(q,sizeof q,L"qoi",data)&&data.px[1]==0xffff0000);
    CHECK(!rawDecode(q,sizeof q-1,L"qoi",data));
    const unsigned char tga[]={0,0,10,0,0,0,0,0,0,0,0,0,2,0,1,0,24,32,129,0,255,0};
    CHECK(rawDecode(tga,sizeof tga,L"tga",data)&&data.px[1]==0xff00ff00);
    CHECK(!rawDecode(tga,sizeof tga-1,L"tga",data));
    CHECK(rawDecode(tga,sizeof tga,L"tga",data));
    CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
    for(auto end:{L".png",L".jpg"}){
        Str dest=Str(path)+std::to_wstring(GetCurrentProcessId())+end;
        CHECK(save(data,path,dest,false,false));
        CHECK(!save(data,path,dest,false,false));
        auto p=decode(dest);
        CHECK(p&&p->w==2&&p->h==1&&((p->px[0]>>8)&255)>240);
        CHECK(decode(dest,0,1)->w==1);
        CHECK(DeleteFileW(dest.c_str()));
    }
    CoUninitialize();
    return 0;
}
