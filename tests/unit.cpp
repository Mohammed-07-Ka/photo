#include <objbase.h>
#include "tools.h"
#include "image.h"
#include "updater.h"
#include <cstdio>
#include <cstring>
using namespace lp;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"Failed at %d: %s\n",__LINE__,#x);return 1;}}while(false)
static int updates(){
    using namespace lp::update;
    CHECK(newer(L"1.2.2",L"v1.2.3"));
    CHECK(newer(L"1.2.9",L"1.10.0")&&!newer(L"1.10.0",L"1.2.9"));
    for(auto tag:{L"v1.2.2",L"v1.2",L"v1.3.0-beta.1",L"v01.3.0",L"2.0.0x",L"v4294967296.1.1",L"",L"v1..3"})
        CHECK(!newer(L"1.2.2",tag));
    for(auto host:{L"api.github.com",L"github.com",L"release-assets.githubusercontent.com",L"objects.githubusercontent.com"})
        CHECK(allowedUrl(Str(L"https://")+host+L"/download?x=1"));
    for(auto url:{L"http://github.com/a",L"https://u@github.com/a",L"https://github.com@evil.com/a",
                  L"https://evil.com/a",L"https://github.com.evil.com/a",L"https://github.com:443/a",
                  L"https://github.com\\evil/a",L"https://github.com/a\r\nx",L"//github.com/a"})
        CHECK(!allowedUrl(url));
    const std::string fields=R"({"tag_name":"v1.2.3","draft":false,"prerelease":false,"assets":)";
    const std::string json=fields+R"([
        {"name":"LocalPhotos.exe","uploader":{"name":"other","draft":true},
         "browser_download_url":"https://github.com/Mohammed-07-Ka/Local_Photo/releases/download/v1.2.3/LocalPhotos.exe"},
        {"browser_download_url":"https://github.com/Mohammed-07-Ka/Local_Photo/releases/download/v1.2.3/SHA256SUMS.txt",
         "name":"SHA256SUMS.txt"}],"body":"\u0645 \"draft\"","extra":[true,false,null,-2.5e+3]})";
    Release r;
    CHECK(parseRelease(json,r)&&r.tag==L"v1.2.3"&&r.direct());
    CHECK(parseRelease(fields+"[]}",r)&&!r.direct());
    for(auto key:{"draft","prerelease"}){
        auto bad=json;bad.replace(bad.find("false",bad.find(key)),5,"true");
        CHECK(!parseRelease(bad,r));
    }
    auto bad=json;bad.replace(bad.find("github.com"),10,"github.com.evil.com");
    CHECK(!parseRelease(bad,r)&&!r.direct());
    bad=json;bad.replace(bad.find("SHA256SUMS.txt"),14,"other");
    CHECK(!parseRelease(bad,r));
    bad=json;bad.replace(bad.rfind("SHA256SUMS.txt"),14,"other");
    CHECK(parseRelease(bad,r)&&!r.direct());
    CHECK(!parseRelease(json.substr(0,json.size()-1),r));
    CHECK(!parseRelease(R"({"tag_name":"v1.2.3","assets":[]})",r));
    CHECK(!parseRelease(fields+"[],\"body\":\"\xff\"}",r));
    CHECK(!parseRelease(json+"!",r)&&!parseRelease(fields+"[{} ,]}",r));
    CHECK(!parseRelease(fields+R"([],"draft":false})",r));
    CHECK(!parseRelease(fields+R"([],"extra":01})",r));
    CHECK(!parseRelease(fields+R"([],"extra":"\uD800"})",r));
    CHECK(!parseRelease(fields+"[],\"extra\":"+std::string(32,'[')+"0"+std::string(32,']')+"}",r));
    CHECK(!parseRelease(json+std::string(256*1024,' '),r));
    std::string hash(64,'a'),entry=hash+"  LocalPhotos.exe\r\n";
    Digest a{},b{};
    CHECK(checksum(hash+"  LocalPhotos-x64.zip\n"+entry,a));
    b.fill(0xaa);CHECK(equal(a,b));
    for(auto& byte:b){byte^=1;CHECK(!equal(a,b));byte^=1;}
    CHECK(!checksum(hash+"  localphotos.exe",a)&&!checksum(hash+"  LocalPhotos.exe.old",a));
    CHECK(!checksum(entry+entry,a)&&!checksum(entry.substr(1),a)&&!checksum("g"+entry.substr(1),a));
    CHECK(!checksum(std::string(16384,' ')+entry,a)&&!checksum("",a));
    CHECK(!x64Image("MZ")&&!x64Image(std::string(1024,'X')));
    IMAGE_DOS_HEADER dos{};dos.e_magic=IMAGE_DOS_SIGNATURE;dos.e_lfanew=sizeof dos;
    IMAGE_NT_HEADERS64 nt{};nt.Signature=IMAGE_NT_SIGNATURE;
    nt.FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;nt.FileHeader.NumberOfSections=1;
    nt.FileHeader.Characteristics=IMAGE_FILE_EXECUTABLE_IMAGE;
    nt.FileHeader.SizeOfOptionalHeader=sizeof nt.OptionalHeader;nt.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    std::string pe(sizeof dos+sizeof nt,0);
    std::memcpy(pe.data(),&dos,sizeof dos);std::memcpy(pe.data()+sizeof dos,&nt,sizeof nt);
    CHECK(x64Image(pe)&&!x64Image(pe.substr(0,pe.size()-1)));
    nt.FileHeader.Machine=IMAGE_FILE_MACHINE_I386;
    std::memcpy(pe.data()+sizeof dos,&nt,sizeof nt);
    CHECK(!x64Image(pe));
    return 0;
}
int wmain(int argc,wchar_t** argv){
    CHECK(updates()==0);
    for(auto bad:{L"\\\\host\\share",L"//host/share",L"\\\\?\\C:\\test",L"https://host",L"C:\\..\\test",L"C:\\file:stream",L"..\\file"})
        CHECK(!local(bad));
    for(auto n:{L".",L"nul.jpg",L"CON",L"COM1.foo",L"AUX ",L"abc\\foo",L"test:123",L"a."})CHECK(!validName(n));
    CHECK(supported(L"صورة.JpG")&&supported(L"a.svg")&&supported(L"x.heic")&&supported(L"x.avif")&&supported(L"x.3fr")&&!supported(L"a.exe"));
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
    CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    // Verify offline SVG rasterization + reject XML entity expansion.
    const char svgOk[]="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\"><rect width=\"64\" height=\"64\" fill=\"#00ff00\"/></svg>";
    Frame svgFrame;
    CHECK(svgDecode(reinterpret_cast<const unsigned char*>(svgOk),sizeof(svgOk)-1,64,false,svgFrame));
    CHECK(svgFrame.w==64&&svgFrame.h==64&&((svgFrame.px[100]>>8)&255)>240&&((svgFrame.px[100]>>24)&255)==255);
    const char svgBad[]="<!DOCTYPE svg [<!ENTITY x \"bomb\">]><svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"></svg>";
    CHECK(!svgDecode(reinterpret_cast<const unsigned char*>(svgBad),sizeof(svgBad)-1,0,false,svgFrame));
    for(auto end:{L".png",L".jpg",L".webp",L".bmp",L".tiff",L".jxr",L".wdp",L".tga",L".qoi",L".ico"}){
        Str dest=Str(path)+std::to_wstring(GetCurrentProcessId())+end;
        CHECK(save(data,path,dest,false,false));
        CHECK(!save(data,path,dest,false,false));
        auto p=decode(dest);
        CHECK(p&&p->w==2&&p->h==1&&((p->px[0]>>8)&255)>240);
        auto smallPic=decode(dest,0,1);
        CHECK(smallPic&&smallPic->w==1);
        CHECK(save(data,dest,dest,true,false));
        CHECK(DeleteFileW(dest.c_str()));
    }
    CHECK(imagePattern().starts_with(L"*.jpg;*.jpeg;")&&imagePattern().ends_with(L"*.dng"));
    CHECK(outputPath(L"p.jpeg",L"jpg",true)==L"p.jpeg");
    CHECK(outputPath(L"p.tif",L"tiff",true)==L"p.tif");
    CHECK(outputPath(L"p.wdp",L"jxr",true)==L"p.jxr");
    Frame large;CHECK(large.allocate(512,256));
    std::fill(large.px.begin(),large.px.end(),0x80abcdef);
    large.px[0]=0x10203040;
    Str fixture=Str(path)+std::to_wstring(GetCurrentProcessId())+L"-test.png";
    CHECK(save(large,path,fixture,false,false));
    auto source=decode(fixture);CHECK(source&&source->px==large.px);
    auto stamp=source->modified;
    auto preview=decode(fixture,0,0,false,{},{nullptr,0,false,128,128});
    CHECK(preview&&preview->reduced&&preview->w==128&&preview->h==64);
    CHECK(preview->sourceW==512&&preview->sourceH==256);
    CHECK(!decode(fixture,0,0,false,{},{nullptr,0,false,1920,1080})->reduced);
    for(auto type:{L"tga",L"qoi",L"webp",L"ico",L"jpg",L"tiff"}){
        auto copy=outputPath(fixture,type,false);
        CHECK(saveEdited(nullptr,large,fixture,copy,false,false,stamp)==SaveResult::saved);
        auto out=decode(copy);CHECK(out&&unchanged(fixture,stamp));
        CHECK(outputPath(fixture,type,false)!=copy);
        if(ext(copy)!=L"ico"){
            auto preview=decode(copy,0,0,false,{},{nullptr,0,false,160,60});
            CHECK(preview&&preview->reduced&&preview->w==120&&preview->h==60);
            CHECK(preview->sourceW==512&&preview->sourceH==256&&preview->modified==out->modified);
            unsigned count=0;for(auto n:preview->hist)count+=n;
            CHECK(count==120*60);
        }
        if(ext(copy)==L"ico")CHECK(out->w==256&&out->h==128);
        else if(ext(copy)==L"webp")CHECK((out->px[0]>>24)==16&&(out->px[1]>>24)==128);
        else if(ext(copy)==L"jpg")CHECK((out->px[1]>>24)==255&&((out->px[1]>>16)&255)>185);
        else CHECK(out->px==large.px);
        CHECK(DeleteFileW(copy.c_str()));
    }
    std::atomic_uint epoch{5};
    auto canceledOutput=outputPath(fixture,L"png",false);
    CHECK(!save(large,fixture,canceledOutput,false,false,stamp+1));
    CHECK(!local(canceledOutput)&&unchanged(fixture,stamp));
    CHECK(!decode(fixture,0,0,false,{},{&epoch,4,true}));
    CHECK(decode(fixture,0,0,false,{},{&epoch,5,true}));
    Frame limited;limited.pixelLimit=neighborPixels;
    CHECK(!limited.allocate(4096,2305));
    auto target=outputPath(fixture,L"qoi",true);
    CHECK(save(data,path,target,false,false));
    CHECK(saveEdited(nullptr,large,fixture,target,true,false,stamp)==SaveResult::failed);
    auto conflict=decode(target);
    CHECK(unchanged(fixture,stamp)&&conflict&&conflict->w==2);
    CHECK(DeleteFileW(target.c_str()));
    CHECK(saveEdited(nullptr,large,fixture,target,true,false,stamp+1)==SaveResult::failed);
    CHECK(!local(target)&&unchanged(fixture,stamp));
    {
        auto lock=readFile(fixture);CHECK(lock);
        CHECK(saveEdited(nullptr,large,fixture,target,true,false,stamp)==SaveResult::originalKept);
        auto converted=decode(target);
        CHECK(unchanged(fixture,stamp)&&converted&&converted->px==large.px);
    }
    CHECK(DeleteFileW(target.c_str()));
    CHECK(saveEdited(nullptr,large,fixture,target,true,false,stamp)==SaveResult::saved);
    auto converted=decode(target);
    CHECK(!local(fixture)&&converted&&converted->px==large.px);
    CHECK(DeleteFileW(target.c_str()));
    // Verify HEIC/AVIF container reader rejects invalid buffers cleanly.
    const unsigned char notHeif[]="not a valid heif/avif container!";
    Frame hf;
    CHECK(!heifDecode(notHeif,sizeof(notHeif),0,false,hf));
    bool fixtures=argc>1&&Str(argv[1])==L"--fixtures";
    for(int i=fixtures?2:1;i<argc;i++){
        auto image=decode(argv[i]);
        CHECK(image&&image->w&&image->h&&!image->px.empty());
        if(fixtures&&name(argv[i])==L"test.jpg"){
            CHECK(image->w==8&&image->h==8);
            CHECK(image->info.find(L"Test camera")!=Str::npos&&image->info.find(L"200")!=Str::npos);
            CHECK(image->gps==L"12.500000N  34.250000E");
            for(auto file:{L"copy-keep.jpg",L"copy-clean.jpg",L"copy-clean.png"}){
                Str dest=join(parent(argv[i]),file);
                bool keep=Str(file)==L"copy-keep.jpg";
                CHECK(save(*image,argv[i],dest,false,keep));
                CHECK(!save(*image,argv[i],dest,false,keep));
                auto saved=decode(dest);
                CHECK(saved&&saved->w==8&&saved->h==8);
                CHECK(keep?(saved->info==image->info&&saved->gps==image->gps):(saved->info.empty()&&saved->gps.empty()));
            }
        }
        auto thumb=decode(argv[i],0,160);
        CHECK(thumb&&thumb->w<=160&&thumb->h<=160);
        if(fixtures&&(name(argv[i])==L"test.gif"||name(argv[i])==L"test.tiff"))CHECK(image->count==2);
        if(image->count>1){
            auto second=decode(argv[i],1,0,false,image);
            CHECK(second&&second->px!=image->px);
            if(image->gif)CHECK(second->delay==70);
        }
        printf("%ux%u (%u frames), thumb %ux%u\n",image->w,image->h,image->count,thumb->w,thumb->h);
    }
    CoUninitialize();
    return 0;
}
