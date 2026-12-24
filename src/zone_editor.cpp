#include "zone_editor.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace smb::zones {
namespace {
bool closeEdge(double x,double y,double tol){return std::abs(x-y)<=tol;}
Point clampTo(Point p,Rect r){
    return {std::clamp(p.x,r.l,r.r),std::clamp(p.y,r.t,r.b)};
}
Rect constrain(Rect r,Rect work,int h) {
    if(!h){
        if(r.width()>work.width() || r.height()>work.height())return r;
        return offset(r,{std::clamp(r.l,work.l,work.r-r.width())-r.l,
                         std::clamp(r.t,work.t,work.b-r.height())-r.t});
    }
    if(h&West)r.l=std::max(work.l,std::min(r.l,r.r-minWidth));
    if(h&East)r.r=std::min(work.r,std::max(r.r,r.l+minWidth));
    if(h&North)r.t=std::max(work.t,std::min(r.t,r.b-minHeight));
    if(h&South)r.b=std::min(work.b,std::max(r.b,r.t+minHeight));
    return r;
}
}
bool Draft::contains(unsigned key) const {return std::find(selection.begin(),selection.end(),key)!=selection.end();}
std::vector<unsigned> Draft::shown() const {
    std::vector<unsigned> list;
    for(auto& z:profile().items)if(z.front==front && z.extra==surfaceId)list.push_back(z.id);
    return list;
}
Action Draft::button(Point p) const {
    for(auto it=controls.rbegin();it!=controls.rend();++it)if(it->r.has(p))return it->action;
    return Action::Nil;
}
void Draft::setProblem(Problem problem) {hint=problemText(problem);}
void Draft::commit(SelectionState old) {
    if(book==old.book && setup==old.setup)return;
    if(past_.size()>=48)past_.erase(past_.begin());
    past_.push_back(std::move(old));future_.clear();
    std::erase_if(selection,[&](auto key){auto z=lookup(profile(),key);return !z || z->front!=front || z->extra!=surfaceId;});
}
void Draft::replace(SelectionState state) {
    cancelGesture();cancelPreview();
    static_cast<SelectionState&>(*this)=std::move(state);syncDesk();
}
void Draft::change(Book next) {
    cancelGesture();cancelPreview();
    auto previous=static_cast<const SelectionState&>(*this);
    book=std::move(next);selection.clear();
    if(!isPhysical())cycle(1);
    commit(std::move(previous));
}
void Draft::undo() {
    cancelGesture();
    if(!past_.empty()) {
        future_.push_back(*this);replace(std::move(past_.back()));past_.pop_back();
    }
}
void Draft::redo() {
    cancelGesture();
    if(!future_.empty()) {
        past_.push_back(*this);replace(std::move(future_.back()));future_.pop_back();
    }
}
void Draft::pick(unsigned key,bool extend) {
    layer=-1;tab=0;
    if(!extend)selection.clear();
    if(!key)return;
    if(extend && contains(key))std::erase(selection,key);
    else if(auto z=lookup(profile(),key);z && z->front==front && z->extra==surfaceId) selection.insert(selection.begin(),key);
}
void Draft::cycle(int dir) {
    auto visible=shown();
    if(visible.empty()){selection.clear();layer=front?-1:Notebook;return;}
    auto it=std::find(visible.begin(),visible.end(),id());
    int n=int(visible.size()),i=it==visible.end()?(dir<0?n-1:0):(int(it-visible.begin())+dir+n)%n;
    pick(visible[size_t(i)]);
}
void Draft::jump(unsigned i) {
    if(i>=book.layouts.size())return;
    Book next=book;next.active=i;change(std::move(next));
}
void Draft::choose(Preset layout) {
    auto old=static_cast<const SelectionState&>(*this);
    cancelGesture();
    preset(profile(),desk,front,layout,surfaceId);
    selection.clear();cycle(1);
    commit(std::move(old));
    if(shown().empty() && layout!=Preset::Empty) hint=L"Sem espaço livre. Desenhe uma zona menor.";
}
void Draft::rename(std::wstring title,bool profileName) {
    if(!validName(title)) {hint=L"Use um nome de 1 a 40 caracteres.";return;}
    auto old=static_cast<const SelectionState&>(*this);
    if(profileName) {
        if(!uniqueName(book,title,int(book.active))){hint=L"Este nome de perfil já está em uso.";return;}
        profile().name=std::move(title);
    } else if(auto z=selected();z && !z->locked)z->name=std::move(title);
    commit(std::move(old));
}
void Draft::recolor(unsigned color) {
    auto old=static_cast<const SelectionState&>(*this);
    for(auto key:selection)if(auto z=lookup(profile(),key);z && !z->locked)z->color=color;
    commit(std::move(old));
}
void Draft::anchor(Anchor a) {
    auto z=selected();if(!z || z->locked || a>=Anchor::Count)return;
    auto old=static_cast<const SelectionState&>(*this);auto r=resolve(*z,profile(),desk).area;
    auto frame=reference(surface(),a);
    if(!usable(frame)) {setProblem(Problem::NoSpace);return;}
    if(a>=Anchor::LeftOf && !frame.includes(r))r=frame;
    bind(*z,surface(),r,a);commit(std::move(old));
}
void Draft::action(Action a,bool fast) {
    if(a==Action::Simulate && preview){cancelPreview();return;}
    if((a==Action::Redraw && drawingNotebook()) || (a==Action::AddBlock && drawingBlock())) {
        cancelGesture();return;
    }
    cancelGesture();
    if(a!=Action::Focus)cancelPreview();
    if(a>=Action::SelectNotebook && a<Action::FirstSwatch){changePhysical(a,fast);return;}
    if(a>=Action::QuickZone) {
        unsigned i=unsigned(a)-unsigned(Action::QuickZone);
        if(i<profile().items.size()) {
            auto& z=profile().items[i];
            if(!z.extra.empty() && !findScreen(screens_,z.extra)){hint=problemText(Problem::Disconnected);return;}
            bool extend=front==z.front && surfaceId==z.extra && fast;
            surfaceId=z.extra;
            if(!surfaceId.empty())extraId=surfaceId;
            front=z.front;pick(z.id,extend);
        }
        return;
    }
    if(a>=Action::FirstSwatch && int(a)<int(Action::FirstSwatch)+int(std::size(swatches))) {
        recolor(swatches[int(a)-int(Action::FirstSwatch)]);return;
    }
    auto old=static_cast<const SelectionState&>(*this);
    auto& p=profile();auto z=selected();
    auto changeNumber=[&](int& n,bool up,int step,int low,int high){
        n=std::clamp(n+(up?1:-1)*step*(fast?5:1),low,high);
    };
    switch(a) {
    case Action::Undo:undo();return;
    case Action::Redo:redo();return;
    case Action::ExtraZones:
        if(auto extra=extraScreen()) {
            surfaceId=extra->id;front=true;layer=-1;selection.clear();tab=0;cycle(1);
            if(!selected())hint=L"Desenhe uma zona ou escolha um modelo para esta tela.";
        }
        return;
    case Action::Rear:case Action::Front:
        surfaceId.clear();
        front=a==Action::Front;selection.clear();
        if(front)cycle(1);else selectPhysical(Notebook);
        tab=0;return;
    case Action::Magnetic:p.magnets=!p.magnets;setup.prefs.magnets=p.magnets;break;
    case Action::DrawZone:
        if(p.items.size()>=limit){setProblem(Problem::Full);return;}
        drawing=true;tab=0;return;
    case Action::Next:case Action::Previous:cycle(a==Action::Next?1:-1);return;
    case Action::Focus:full=!full;return;
    case Action::PhotoPrint:setup.prefs.capture.print=!setup.prefs.capture.print;break;
    case Action::DockLeft:case Action::DockRight:case Action::DockTop:case Action::DockBottom:case Action::NativeDock: {
        auto dock=currentDock();
        dock.edge=Edge(int(a)-int(Action::DockLeft));
        if(dock.edge==Edge::None)dock.band=Band::All;
        setDock(dock);return;
    }
    case Action::TabDocks:case Action::TabDesks:case Action::TabPhotos:
    case Action::TabZone:case Action::TabCursor:case Action::TabLayout:case Action::TabProfiles:case Action::TabOptions:
        tab=int(a)-int(Action::TabZone);return;
    case Action::SelectAll:selection=shown();layer=-1;tab=0;return;
    case Action::Clear:choose(Preset::Empty);return;
    case Action::Lock:
        if(z) {
            bool lock=!z->locked;
            for(auto key:selection)if(auto item=lookup(p,key)) {
                auto target=resolve(*item,p,desk);
                if(target.valid())bind(*item,desk.get(item->front,item->extra),target.area,item->anchor);
                item->locked=lock;
            }
        }
        break;
    case Action::Aspect:if(z && !z->locked)z->aspect=!z->aspect;break;
    case Action::SplitX:case Action::SplitY:setProblem(split(p,desk,id(),a==Action::SplitX));break;
    case Action::CopyZone:{
        unsigned key=0;setProblem(duplicate(p,desk,id(),key));if(key)pick(key);break;
    }
    case Action::Join:
        if(selection.size()!=2){hint=L"Selecione duas zonas vizinhas com Ctrl + clique.";return;}
        setProblem(merge(p,desk,id(),selection[1]));break;
    case Action::Erase:
        if(isPhysical()){if(layer>=Extra)changePhysical(Action::RemoveBlock,false);else hint=L"O notebook define a área protegida.";return;}
        if(std::any_of(selection.begin(),selection.end(),[&](auto key){return lookup(p,key)->locked;})){
            setProblem(Problem::Locked);return;
        }
        for(auto key:selection)remove(p,key);
        selection.clear();cycle(1);break;
    case Action::EqualX:case Action::EqualY:
        setProblem(distribute(p,desk,selection,a==Action::EqualX));break;
    case Action::Active:p.enabled=!p.enabled;break;
    case Action::ModifierType:p.modifier=Modifier((unsigned(p.modifier)+1)%unsigned(Modifier::Count));break;
    case Action::GapDown:case Action::GapUp:changeNumber(p.gap,a==Action::GapUp,1,0,100);break;
    case Action::PadDown:case Action::PadUp:changeNumber(p.margin,a==Action::PadUp,1,0,100);break;
    case Action::OpacityDown:case Action::OpacityUp:changeNumber(p.opacity,a==Action::OpacityUp,5,15,90);break;
    case Action::Adapt:changeAdaptation(p,desk,!p.adapt);break;
    case Action::Reflow:p.reflow=!p.reflow;break;
    case Action::Preserve:p.restore=!p.restore;break;
    case Action::Maximize:p.maximize=!p.maximize;break;
    case Action::RememberApps:p.remember=!p.remember;break;
    case Action::ClearRules:p.rules.clear();break;
    case Action::RestoreProfile:book.resume=!book.resume;break;
    case Action::NumberKeys:book.hotkeys=!book.hotkeys;break;
    case Action::NumberMods:book.modifiers=book.modifiers==7?3:book.modifiers==3?5:book.modifiers==5?6:7;break;
    default:return;
    }
    commit(std::move(old));
}

int Draft::handleAt(Point p,Point tol) const {
    if(preview || isDrawing())return Draw;
    int physical=physicalTarget(p,tol);
    if(physical>=0)return physicalHandle(surface().holes.at(size_t(physical)),p,tol);
    auto z=selected();
    if(!z || z->locked) return Outside;
    auto r=resolve(*z,profile(),desk).area;
    if(p.x<r.l-tol.x || p.x>r.r+tol.x || p.y<r.t-tol.y || p.y>r.b+tol.y)return Outside;
    int h=0;
    if(closeEdge(p.x,r.l,tol.x))h|=West;
    else if(closeEdge(p.x,r.r,tol.x))h|=East;
    if(closeEdge(p.y,r.t,tol.y))h|=North;
    else if(closeEdge(p.y,r.b,tol.y))h|=South;
    if(!h && !r.has(p))return Outside;
    // Nested zones must be selectable even when a larger one is selected.
    if(!h && at(profile(),desk,p,false)!=z)return Outside;
    return h;
}
void Draft::begin(Point p,Point tol,bool multi) {
    hint.clear();
    if(isDragging() || preview)return;
    auto& w=surface();
    int physical=physicalTarget(p,tol);
    if(physical>=0) {startPhysical(p,tol,physical);return;}
    auto h=handleAt(p,tol);
    auto item=at(profile(),desk,p,false);
    if(!drawing && multi) {if(item)pick(item->id,true);return;}
    if(h==Outside) {
        if(!item) {
            if(!w.work.has(p) || w.covered(p)) {setProblem(Problem::Hidden);return;}
            pick(0);h=Draw;
        } else {pick(item->id);h=Pan;}
    }
    if(h==Draw) {
        if(!w.work.has(p) || w.covered(p)) {setProblem(Problem::Hidden);return;}
        if(profile().items.size()>=limit){setProblem(Problem::Full);return;}
        drag=Drag{0,Draw,{},Rect{p.x,p.y,p.x,p.y},p};return;
    }
    auto* z=selected();
    if(!z)return;
    tab=0;
    if(z->locked) {setProblem(Problem::Locked);return;}
    auto r=resolve(*z,profile(),desk).area;
    drag=Drag{z->id,h,r,r,p};
}
void Draft::track(Point pos,bool free) {
    if(moving_) {
        moving_->track(relative(pos),free || !profile().magnets);
        setup.physical=moving_->draft.physical;syncDesk();
        return;
    }
    if(!drag)return;
    auto& moving=*drag;
    auto r=moving.initial;
    auto& w=surface();int h=moving.handle;
    Point p=clampTo(pos,w.work);
    auto delta=p-moving.start;
    if(!delta.x && !delta.y && !moving.moved)return;
    moving.moved=true;
    if(h==Draw) {
        r={std::min(p.x,moving.start.x),std::min(p.y,moving.start.y),
           std::max(p.x,moving.start.x),std::max(p.y,moving.start.y)};
    } else if(h==Pan) r=offset(r,delta);
    else {
        if(h&West)r.l+=delta.x;
        if(h&North)r.t+=delta.y;
        if(h&East)r.r+=delta.x;
        if(h&South)r.b+=delta.y;
    }
    r=pixels(r);
    if(!free && profile().magnets)r=magnet(profile(),desk,front,moving.zone,r,h==Draw?15:h,14.,surfaceId);
    if(h!=Draw)r=constrain(r,w.work,h);
    moving.candidate=r;
    if(!usable(r))moving.problem=Problem::Small;
    else {
        Zone temp;temp.front=front;temp.extra=surfaceId;
        bind(temp,w,r,Anchor::Relative);
        moving.problem=resolve(temp,profile(),desk).problem;
    }
    setProblem(moving.problem);
}
void Draft::finish(bool accept) {
    if(moving_) {
        moving_->finish(accept);
        setup.physical=std::move(moving_->draft.physical);layer=moving_->layer;
        auto previous=std::move(*priorPhysical_);
        moving_.reset();priorPhysical_.reset();drawLayer_=-1;
        if(!accept || setup==previous.setup) {
            if(!accept || layer>=int(setup.physical.extra.size())+1) {
                layer=previous.layer;selection=previous.selection;
            }
        }
        syncDesk();if(accept)commit(std::move(previous));return;
    }
    if(!drag)return;
    Drag item=*drag;drag.reset();drawing=false;
    if(!accept || !item.moved || item.problem!=Problem::Ok)return;
    auto old=static_cast<const SelectionState&>(*this);
    auto& s=surface();auto r=item.candidate;
    if(item.handle==Draw) {
        unsigned key=add(profile(),desk,front,r,preferred(s,r),{},0,surfaceId);
        if(!key){setProblem(Problem::Small);return;}
        pick(key);
    } else if(auto* z=lookup(profile(),item.zone);z && !z->locked) {
        auto a=z->anchor;
        if(a>=Anchor::LeftOf && !reference(s,a).includes(r))a=preferred(s,r);
        bind(*z,s,r,a);
    }
    commit(std::move(old));
}
void Draft::nudge(int x,int y,bool resize) {
    cancelGesture();
    if(isPhysical()){adjustPhysical(resize?((x?East:0)|(y?South:0)):Pan,x,y);return;}
    auto z=selected();if(!z)return;
    if(z->locked){setProblem(Problem::Locked);return;}
    auto box=resolve(*z,profile(),desk).area;
    int h=resize?((x?East:0)|(y?South:0)):Pan;
    drag=Drag{z->id,h,box,box,box.centre()};
    track(box.centre()+Point{double(x),double(y)},true);finish();
}
void Draft::cancelGesture() {
    if(moving_)finish(false);
    drag.reset();drawing=false;drawLayer_=-1;hint.clear();
}
std::wstring numberChord(unsigned mods) {
    std::wstring text;
    if(mods&2)text+=L"Ctrl + ";
    if(mods&1)text+=L"Alt + ";
    if(mods&4)text+=L"Shift + ";
    return text;
}
} // namespace smb::zones
