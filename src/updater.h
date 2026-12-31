#pragma once
#include "local.h"
#include <array>
#include <string_view>
#include <thread>

namespace lp::update {
struct Release {
    Str tag,exe,sums;
    bool direct()const{return !exe.empty()&&!sums.empty();}
};
using Digest=std::array<unsigned char,32>;
bool newer(std::wstring_view current,std::wstring_view tag);
bool allowedUrl(std::wstring_view url);
bool parseRelease(std::string_view json,Release& release);
bool checksum(std::string_view sums,Digest& digest);
bool equal(const Digest& a,const Digest& b);
bool x64Image(std::string_view bytes);

constexpr UINT message=WM_APP+2;
enum class State {
    Hidden,Available,Downloading,Verifying,Ready,DownloadError,VerifyError,FolderError,InstallError,RecoveryError,
    Current,CheckError
};
void cleanup();
struct Package;
struct Updater {
    Updater();
    ~Updater();
    State state=State::Hidden;
    Release release;
    bool automatic=true;
    void startup(HWND window);
    void check(bool manual);
    bool toggle();
    void download();
    State complete(State result);
    bool install(const Str& image);
    void later();
    void stop();
private:
    HWND window{};
    HANDLE cancel{};
    std::thread worker;
    bool requested=false;
    Release found;
    std::unique_ptr<Package> package;
    void start(bool downloading);
    State query();
    State prepare();
    void join();
};
}
