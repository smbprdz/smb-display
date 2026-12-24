#include "zone_editor.hpp"
#include "recognition.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace smb::zones {
using A=Action;
int Draft::physicalHandle(Rect r,Point p,Point tolerance) {
    if(p.x<r.l-tolerance.x || p.x>r.r+tolerance.x ||
       p.y<r.t-tolerance.y || p.y>r.b+tolerance.y)return Outside;
    int h=Pan;
    if(std::abs(p.x-r.l)<=tolerance.x)h|=West;
    else if(std::abs(p.x-r.r)<=tolerance.x)h|=East;
    if(std::abs(p.y-r.t)<=tolerance.y)h|=North;
    else if(std::abs(p.y-r.b)<=tolerance.y)h|=South;
    return h;
}
Draft::Draft(Settings settings,Screens screens,Book profiles):screens_(std::move(screens)) {
    setup=std::move(settings);book=std::move(profiles);
    liveKeys=setup.prefs.keys;
    if(book.layouts.empty() || book.active>=book.layouts.size())throw std::invalid_argument("No profile");
    desk=workspace(setup,screens_);
    selectPhysical(Notebook);
}
void Draft::syncDesk() {
    const auto rear=findScreen(screens_,setup.rear),frontScreen=findScreen(screens_,setup.front);
    if(!rear || !frontScreen)throw std::invalid_argument("Screen not found");
    // Intermediate gestures can cross a portal. Paint the proposed desk even
    // while invalid, but require the normal validator before trial or commit.
    auto layout=makeLayout(rear->area,frontScreen->area,setup.physical.geometry(),setup.tuning);
    desk.displays[0]={rear->area,rear->work,{layout.frame}};
    desk.displays[0].holes.insert(desk.displays[0].holes.end(),layout.extra.begin(),layout.extra.end());
    desk.displays[1]={frontScreen->area,frontScreen->work,{}};
    populateExtras(desk,setup,screens_);
    if(!surfaceId.empty() && desk.get(true,surfaceId).display.width()<=0) {
        surfaceId.clear();front=false;layer=Notebook;selection.clear();
    }
    if(front || layer>=int(desk.displays[0].holes.size()))layer=-1;
    if(isPhysical())selection.clear();
    if(appIndex>=setup.prefs.pauseApps.size())appIndex=0;
}
size_t Draft::conflicts() const {
    size_t n=0;
    for(auto& p:book.layouts)n+=size_t(problems(p,desk));
    return n;
}
Point Draft::relative(Point p) const {
    auto r=desk.get(false).display;
    return {(p.x-r.l)/r.width(),(p.y-r.t)/r.height()};
}
void Draft::previewStart(Point p) {
    if(preview)preview->start(relative(p));
}
void Draft::previewDrag(Point p) {
    if(preview)preview->drag(relative(p));
}
void Draft::selectPhysical(int index) {
    cancelGesture();cancelPreview();
    if(index<0 || index>=int(desk.get(false).holes.size()))return;
    front=false;surfaceId.clear();selection.clear();layer=index;tab=0;
}
void Draft::cycleAll(int dir) {
    if(front) {cycle(dir);tab=0;return;}
    auto list=shown();
    int physicalCount=int(surface().holes.size());
    int count=physicalCount+int(list.size());
    if(!count)return;
    auto found=std::find(list.begin(),list.end(),id());
    int current=isPhysical()?layer:found==list.end()?0:physicalCount+int(found-list.begin());
    int next=(current+dir+count)%count;
    if(next<physicalCount)selectPhysical(next);
    else pick(list[size_t(next-physicalCount)]);
    tab=0;
}
void Draft::changeDesk(DeskState next) {
    cancelGesture();cancelPreview();
    auto old=static_cast<const SelectionState&>(*this);
    static_cast<DeskState&>(*this)=std::move(next);
    front=false;surfaceId.clear();selection.clear();layer=Notebook;tab=0;
    syncDesk();commit(std::move(old));
}
void Draft::setSetup(Settings next) {
    cancelGesture();cancelPreview();
    auto old=static_cast<const SelectionState&>(*this);
    setup=std::move(next);syncDesk();commit(std::move(old));
}
void Draft::chooseMonitor(bool rear,size_t index) {
    if(index>=screens_.size())return;
    auto next=setup;
    auto& key=rear?next.rear:next.front;
    auto& other=rear?next.front:next.rear;
    if(key==screens_[index].id)return;
    if(other==screens_[index].id)std::swap(key,other);
    else key=screens_[index].id;
    next.signature=pairKey(next,screens_);
    std::erase_if(next.docks,[&](const Dock& d){return d.id==next.front || d.id==next.rear;});
    suggestDocks(next,screens_);
    setSetup(std::move(next));
}
const Screen* Draft::extraScreen() const {
    const Screen* fallback=nullptr;
    for(const auto& screen:screens_) {
        if(screen.id==setup.front || screen.id==setup.rear)continue;
        if(screen.id==extraId)return &screen;
        if(!fallback)fallback=&screen;
    }
    return fallback;
}
Dock Draft::currentDock() const {
    if(auto screen=extraScreen()) {
        if(auto dock=dockFor(setup,screen->id))return *dock;
        return Dock{screen->id};
    }
    return {};
}
void Draft::setDock(Dock dock) {
    auto next=setup;
    if(!connectScreen(next,screens_,dock)) {
        hint=issueText(Issue::Docking);return;
    }
    setSetup(std::move(next));
    if(dock.edge!=Edge::None) {
        surfaceId.clear();front=dock.front;selection.clear();layer=front?-1:Notebook;
    }
    tab=6;
}
void Draft::editVersion(Action a,std::wstring name,size_t index) {
    DeskState next=*this;
    bool ok=false;
    if(a==Action::DeskMenu || a==Action::DeskDelete) {
        ok=switchDesk(next.book,next.setup,screens_,index,a==Action::DeskDelete);
        if(!ok){hint=L"Esta mesa precisa das telas e das medidas com que foi salva.";return;}
    } else if(a==Action::DeskCopy && validity()==Issue::Ok)ok=copyDesk(next.book,next.setup,std::move(name));
    else if(a==Action::DeskRename) {
        if(name==book.deskName)return;
        if(availableName(book,name)){next.book.deskName=std::move(name);ok=true;}
    }
    if(!ok){hint=L"Confira a mesa e use um nome exclusivo. Limite de 16 mesas.";return;}
    changeDesk(std::move(next));tab=5;
    hint=L"Revise o mapa. A mesa selecionada será a padrão ao salvar.";
}
void Draft::detect(const std::vector<Rect>& frames) {
    if(validity()!=Issue::Ok){hint=issueText(validity());return;}
    if(book.others.size()+1>=maxDesks){hint=L"Há 16 mesas. Exclua uma versão antes de reconhecer.";return;}
    DeskState next=*this;
    auto result=recognize(next.setup,next.book,screens_,frames);
    if(result.count()){changeDesk(std::move(next));tab=5;}
    hint=result.summary();
}
void Draft::chooseApp(std::wstring name) {
    auto next=setup;
    auto& list=next.prefs.pauseApps;
    if(!appName(name) || list.size()>=64)return;
    for(size_t i=0;i<list.size();++i)if(!_wcsicmp(list[i].c_str(),name.c_str())){appIndex=i;return;}
    appIndex=list.size();list.push_back(std::move(name));
    setSetup(std::move(next));
}
int Draft::physicalTarget(Point p,Point tol) const {
    if(front || drawing || preview)return -1;
    if(drawLayer_>=0)return drawLayer_;
    auto& holes=surface().holes;
    if(isPhysical() && physicalHandle(holes.at(size_t(layer)),p,tol)!=Outside)return layer;
    for(int i=int(holes.size())-1;i>=0;--i)
        if(holes[size_t(i)].has(p))return i;
    return -1;
}
void Draft::startPhysical(Point p,Point tol,int index) {
    if(index<0)return;
    bool drawingArea=drawLayer_>=0;
    auto& r=desk.get(false).display;
    if(drawingArea && !r.has(p))return;
    int h=drawingArea?Draw:physicalHandle(surface().holes.at(size_t(index)),p,tol);
    if(h==Outside)return;
    moving_.emplace(setup,screens_);
    moving_->draft.prefs.magnets=profile().magnets;
    auto& m=*moving_;
    if(!drawingArea)m.select(index);
    else {
        m.redrawing=index==Notebook;
        m.drawing=true;
    }
    m.begin(relative(p),h);
    if(!m.dragging()){moving_.reset();return;}
    priorPhysical_=static_cast<SelectionState&>(*this);
    tab=0;layer=m.layer;selection.clear();
    setup.physical=m.draft.physical;syncDesk();
}
void Draft::adjustPhysical(int handle,int dx,int dy) {
    if(!isPhysical())return;
    Editor model(setup,screens_);model.select(layer);
    model.nudge(handle,dx,dy);
    setSetup(std::move(model.draft));
}
void Draft::changePhysical(Action a,bool fast) {
    int step=fast?10:1;
    if(a>=A::LeftLess && a<=A::BottomMore) {
        int i=int(a)-int(A::LeftLess);
        int value=i%2==1?step:-step;
        constexpr int sides[]={West,North,East,South};
        auto h=sides[i/2];
        if(h==West || h==East)adjustPhysical(h,value,0);
        else adjustPhysical(h,0,value);
        return;
    }
    auto next=setup;
    auto& mood=next.tuning;
    switch(a) {
    case A::SelectNotebook:selectPhysical(Notebook);return;
    case A::Redraw:case A::AddBlock:
        if(a==A::AddBlock && setup.physical.extra.size()>=maxBlocks) {
            hint=L"Limite de bloqueios atingido.";return;
        }
        selectPhysical(Notebook);
        drawLayer_=a==A::Redraw?Notebook:Extra+int(next.physical.extra.size());
        return;
    case A::RemoveBlock:
        if(layer<Extra || front)return;
        next.physical.extra.erase(next.physical.extra.begin()+(layer-Extra));
        setSetup(std::move(next));selectPhysical(Notebook);return;
    case A::ResetPhysical:
        next.physical=Placement{};next.tuning=Tuning{};
        setSetup(std::move(next));selectPhysical(Notebook);return;
    case A::Labels:next.prefs.labels=!next.prefs.labels;break;
    case A::PassLeft:case A::PassRight:case A::PassTop: {
        auto& gate=mood.portals[int(a)-int(A::PassLeft)];gate=!gate;break;
    }
    case A::GainLess:case A::GainMore:
        mood.speed=std::clamp((std::round(mood.speed*20)+(a==A::GainLess?-1:1))/20.,.25,4.);break;
    case A::ForceLess:case A::ForceMore:
        mood.threshold=std::clamp(mood.threshold+(a==A::ForceLess?-.5:.5),0.,16.);break;
    case A::LockLess:case A::LockMore:
        mood.hysteresis=std::clamp(mood.hysteresis+(a==A::LockLess?-.5:.5),0.,24.);break;
    case A::Raw:next.prefs.rawEdges=!next.prefs.rawEdges;break;
    case A::PauseFull:next.prefs.pauseFullScreen=!next.prefs.pauseFullScreen;break;
    case A::NextApp:
        if(!next.prefs.pauseApps.empty())appIndex=(appIndex+1)%next.prefs.pauseApps.size();
        return;
    case A::RemoveApp:
        if(appIndex>=next.prefs.pauseApps.size())return;
        next.prefs.pauseApps.erase(next.prefs.pauseApps.begin()+appIndex);
        appIndex=0;break;
    case A::Simulate:
        if(validity()!=Issue::Ok){hint=issueText(validity());return;}
        selectPhysical(Notebook);
        preview.emplace(compile(setup,screens_));return;
    default:return;
    }
    setSetup(std::move(next));
}
} // namespace smb::zones
