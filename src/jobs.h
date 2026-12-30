#pragma once
#include "image.h"
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <atomic>
namespace lp {
constexpr UINT ready=WM_APP+1;
using Done=std::function<void()>;
struct Worker {
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::function<Done()>> tasks;
    std::deque<Done> results;
    std::atomic_uint epoch{};
    HWND hwnd=nullptr;
    bool quit=false;
    std::thread thread;
    void start(HWND window){
        hwnd=window;
        thread=std::thread([this]{
            auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            for(;;){
                std::unique_lock lock(mu);
                cv.wait(lock,[&]{return quit||!tasks.empty();});
                if(quit)break;
                unsigned id=epoch;
                auto run=std::move(tasks.front());tasks.pop_front();lock.unlock();
                try{
                    auto done=run();
                    if(done&&epoch==id){
                        std::lock_guard guard(mu);
                        if(!quit&&epoch==id){
                            results.emplace_back([this,id,fn=std::move(done)]{if(epoch==id)fn();});
                            PostMessageW(hwnd,ready,0,0);
                        }
                    }
                }catch(const std::bad_alloc&){}
            }
            if(SUCCEEDED(hr))CoUninitialize();
        });
    }
    void add(std::function<Done()> run){
        std::lock_guard lock(mu);tasks.push_back(std::move(run));cv.notify_one();
    }
    void deliver(){
        std::deque<Done> items;
        {std::lock_guard lock(mu);items.swap(results);}
        for(auto& f:items)f();
    }
    void cancel(){std::lock_guard lock(mu);++epoch;tasks.clear();results.clear();}
    void stop(){
        {std::lock_guard lock(mu);++epoch;quit=true;tasks.clear();cv.notify_one();}
        if(thread.joinable())thread.join();
    }
    ~Worker(){stop();}
};
struct Entry{
    Str path;
    uint64_t date=0,size=0,area=0;
};
std::vector<Entry> list(const Str& folder,int sort,const std::atomic_uint& epoch,unsigned id);
}
