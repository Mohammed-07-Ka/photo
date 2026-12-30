#include "viewer.h"
namespace lp {
void Viewer::open(Str p){
    bool dirPath=local(p,true);
    if(!dirPath&&(!local(p)||!supported(p))){fail();return;}
    if(!abandon())return;
    if(panel==2)panel=0;
    slides=false;playing=false;primary.cancel();secondary.cancel();scanning=false;
    folder=dirPath?p:parent(p);files.clear();index=first=0;
    path=dirPath?Str{}:p;thumbs.clear();pending.clear();last.reset();lastPath.clear();
    if(!dirPath){files.push_back({p});load();}
    else{
        photo.reset();gpu.clear();error.clear();busy=false;edit={};undo.clear();redo.clear();
        SetWindowTextW(win,L"Local Photos");redraw();
    }
    scan();schedule();
}
void Viewer::scan(){
    if(folder.empty())return;
    secondary.cancel();pending.clear();scanning=true;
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
    primary.cancel();busy=true;error.clear();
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
    if(!part&&path==lastPath&&last&&local(path)){done(last);return;}
    primary.add([done,file=path,part,prior=animate?photo:Picture{}]()->Done{
        auto p=decode(file,part,0,false,prior);return [done,p]{done(p);};
    });redraw();
}
void Viewer::move(int to){
    if(to<0||to>=int(files.size())||to==index||!abandon())return;
    auto previousFile=path;auto old=photo;
    index=to;path=files[to].path;
    load();
    if(!old||old->count!=1||old->px.size()*4>48u*1024*1024){last.reset();lastPath.clear();}
    else{last=old;lastPath=previousFile;}
    first=std::max(0,index-3);
    if(!scanning){secondary.cancel();pending.clear();}
}
void Viewer::thumbnails(int count){
    if(scanning||!strip)return;
    for(int i=first;i<std::min(first+count,int(files.size()));++i){
        Str key=files[i].path;
        if(thumbs.contains(key)||!pending.insert(key).second)continue;
        secondary.add([this,key]()->Done{
            auto p=decode(key,0,160);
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
    if(!photo||!gpu.preview)return;
    if(z<=0){zoom=panX=panY=0;}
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
