#include "viewer.h"
namespace lp {
SIZE Viewer::monitorPixels()const{
    MONITORINFO info{sizeof(info)};
    if(GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&info))
        return {info.rcMonitor.right-info.rcMonitor.left,info.rcMonitor.bottom-info.rcMonitor.top};
    return {LONG(gpu.w),LONG(gpu.h)};
}
void Viewer::withOriginal(Done next){
    if(!photo||busy)return;
    if(!photo->reduced){next();return;}
    busy=true;schedule();
    primary.cancel();
    primary.add([this,next,file=path,part=page,stamp=photo->modified,id=primary.epoch.load()]()->Done{
        auto original=decode(file,part,0,false,{},{&primary.epoch,id});
        return [this,next,stamp,original]{
            busy=false;schedule();
            if(!original||!stamp||original->modified!=stamp){fail();return;}
            fitPhoto=photo;photo=original;gpu.clear();refresh=true;
            next();restoreFit();redraw();
        };
    });
}
void Viewer::restoreFit(){
    if(fitPhoto&&!zoom&&panel!=2&&!changed()){
        photo=std::move(fitPhoto);gpu.clear();refresh=true;redraw();
    }
}
void Viewer::open(Str p){
    bool dirPath=local(p,true);
    if(!dirPath&&(!local(p)||!supported(p))){fail();return;}
    if(!abandon())return;
    if(panel==2)panel=0;
    slides=false;playing=false;primary.cancel();secondary.cancel();scanning=false;
    fitPhoto.reset();folder=dirPath?p:parent(p);files.clear();index=first=0;
    path=dirPath?Str{}:p;thumbs.clear();pending.clear();neighbors.clear();
    if(!dirPath){files.push_back({p});load();}
    else{
        photo.reset();gpu.clear();error.clear();busy=false;edit={};undo.clear();redo.clear();
        SetWindowTextW(win,L"Local Photos");redraw();
    }
    scan();schedule();
}
void Viewer::scan(){
    if(folder.empty())return;
    secondary.cancel();pending.clear();neighbors.clear();prefetched=false;scanning=true;
    auto id=secondary.epoch.load();
    secondary.add([this,id,d=folder,s=sort]()->Done{
        auto items=list(d,s,secondary.epoch,id);
        return [this,items=std::move(items)]()mutable{
            scanning=false;
            files=std::move(items);
            auto it=std::find_if(files.begin(),files.end(),[&](auto& e){return !_wcsicmp(path.c_str(),e.path.c_str());});
            if(it!=files.end())index=int(it-files.begin());
            else if(!path.empty()&&local(path)){files.insert(files.begin(),Entry{path});index=0;}
            else if(!files.empty()){
                index=std::clamp(index,0,int(files.size())-1);
                path=files[index].path;load();
            }else{photo.reset();gpu.clear();path.clear();busy=false;error=tr(L"No supported local images",L"لا توجد صور محلية مدعومة");}
            first=std::max(0,index-3);schedule();redraw();
        };
    });
}
void Viewer::schedule(){
    KillTimer(win,1);KillTimer(win,2);
    if(paused||shut||IsIconic(win)||busy)return;
    if(slides&&files.size()>1)SetTimer(win,2,4000,nullptr);
    if(playing&&!slides&&photo&&photo->gif&&photo->count>1)SetTimer(win,1,photo->delay,nullptr);
}
void Viewer::load(unsigned part,bool animate){
    fitPhoto.reset();primary.cancel();busy=true;error.clear();
    if(!animate){
        zoom=panX=panY=0;tool=0;gps=compare=false;cards={};tab=TabCrop;
        playing=false;edit={};undo.clear();redo.clear();
        photo.reset();gpu.clear();
        SetWindowTextW(win,(name(path)+L"  —  Local Photos").c_str());
    }
    schedule();
    auto done=[this,part,animate](Picture p){
        busy=false;photo=std::move(p);page=part;
        if(!photo){
            gpu.clear();playing=false;
            error=tr(L"Unavailable or invalid image • check local codecs",L"صورة تالفة أو غير متاحة • تحقق من الكودك المحلي");
        }else{
            refresh=true;
            if(!animate)playing=panel!=2&&photo->gif&&photo->count>1;
        }
        redraw();schedule();
    };
    if(!part){
        auto cached=neighbors.extract(path);
        if(cached&&(!cached.mapped()->reduced||panel!=2)&&unchanged(path,cached.mapped()->modified)){done(std::move(cached.mapped()));return;}
        auto it=thumbs.find(path);
        if(it!=thumbs.end()&&it->second&&!unchanged(path,it->second->modified))thumbs.erase(it);
    }
    auto screen=panel==2||zoom?SIZE{}:monitorPixels();
    primary.add([this,screen,id=primary.epoch.load(),done,file=path,part,prior=animate?photo:Picture{}]()->Done{
        auto p=decode(file,part,0,false,prior,{&primary.epoch,id,false,UINT(screen.cx),UINT(screen.cy)});return [done,p]{done(p);};
    });redraw();
}
void Viewer::move(int to){
    if(to<0||to>=int(files.size())||to==index||!abandon())return;
    if(!scanning){secondary.cancel();pending.clear();}
    prefetched=false;
    auto previousFile=path;auto old=fitPhoto?fitPhoto:photo;
    bool adjacent=std::abs(to-index)==1;
    index=to;path=files[to].path;
    load();
    neighbors.clear();
    if(adjacent&&old&&old->count==1&&!old->gif&&old->px.size()<=neighborPixels)
        neighbors[previousFile]=std::move(old);
    first=std::max(0,index-3);
}
void Viewer::prefetch(){
    if(prefetched||scanning||busy||!photo||files.size()<2||IsIconic(win))return;
    prefetched=true;
    // At most two 36 MiB frames plus the 15 MiB filmstrip. No lookahead beyond adjacent files.
    for(int i:{index+1,index-1}){
        if(i<0||i>=int(files.size()))continue;
        auto key=files[i].path;
        if(neighbors.contains(key))continue;
        auto screen=monitorPixels();
        secondary.add([this,key,screen,id=secondary.epoch.load()]()->Done{
            auto p=decode(key,0,0,false,{},{&secondary.epoch,id,true,UINT(screen.cx),UINT(screen.cy)});
            if(!p||p->count!=1)return {};
            return [this,key,p]{neighbors[key]=p;};
        });
    }
}
void Viewer::thumbnails(int count){
    if(scanning||!strip)return;
    for(int i=first;i<std::min(first+count,int(files.size()));++i){
        Str key=files[i].path;
        if(thumbs.contains(key)||!pending.insert(key).second)continue;
        secondary.add([this,key,id=secondary.epoch.load()]()->Done{
            auto p=decode(key,0,160,false,{},{&secondary.epoch,id});
            // Direct2D expects premultiplied pixels. Only change the display-only thumbnail.
            if(p)for(auto& pixel:p->px){
                auto a=pixel>>24;
                if(a!=255)pixel=(a<<24)|((((pixel>>16)&255)*a/255)<<16)|
                    ((((pixel>>8)&255)*a/255)<<8)|((pixel&255)*a/255);
            }
            return [this,key,p]{
                pending.erase(key);
                // 160 * 160 * 4 * 152 = 14.84 MiB plus metadata.
                if(thumbs.size()>=152){
                    auto it=thumbs.begin();
                    while(it!=thumbs.end()&&std::any_of(files.begin()+std::min(first,int(files.size())),
                        files.begin()+std::min(first+64,int(files.size())),[&](auto& e){return e.path==it->first;}))++it;
                    if(it!=thumbs.end())thumbs.erase(it);
                }
                thumbs[key]=p;redraw();
            };
        });
    }
}
void Viewer::zoomTo(float z,Point p){
    if(!photo||busy)return;
    if(photo->reduced&&z>0&&(z>scale||z>=1)){
        withOriginal([this,z,p]{zoomTo(z,p);});return;
    }
    if(z<=0){zoom=panX=panY=0;restoreFit();}
    else{
        z=std::clamp(z,.05f,16.f);
        float k=z/scale;
        panX=panX*k+(p.x-(stage.left+stage.right)/2)*(1-k);
        panY=panY*k+(p.y-(stage.top+stage.bottom)/2)*(1-k);
        zoom=z;
    }
    redraw();
}
}
