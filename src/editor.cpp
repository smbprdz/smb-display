#include "editor.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace smb {
namespace {
double bound(double x,double a,double b) {return std::clamp(x,a,std::max(a,b));}
double snap(double x,double tolerance,const std::vector<double>& lines) {
    double result=x;
    for(double a:lines) if(double gap=std::abs(a-x);gap<tolerance) {result=a;tolerance=gap;}
    return result;
}
Rect rectAt(const Placement& c,int layer) {
    if(layer>=Extra && size_t(layer-Extra)<c.extra.size()) return c.extra[layer-Extra];
    return c.notebook;
}
void constrain(Rect& r,Rect box,double w,double h,int handle) {
    if(handle==Pan) {
        auto dx=bound(r.l,box.l,box.r-r.width())-r.l;
        auto dy=bound(r.t,box.t,box.b-r.height())-r.t;
        r={r.l+dx,r.t+dy,r.r+dx,r.b+dy};
    }
    if(handle&West) r.l=bound(r.l,box.l,r.r-w);
    if(handle&East) r.r=bound(r.r,r.l+w,box.r);
    if(handle&North) r.t=bound(r.t,box.t,r.b-h);
    if(handle&South) r.b=bound(r.b,r.t+h,box.b);
    r.l=std::max(r.l,box.l);r.t=std::max(r.t,box.t);
    r.r=std::min(r.r,box.r);r.b=std::min(r.b,box.b);
}
} // namespace
Preview::Preview(Layout layout):layout_(std::move(layout)) {
    position=layout_.front.centre();
}
Point Preview::unit() const {
    auto& r=layout_.rear;
    Point q=position;
    if(auto seam=onExtra()) {
        auto& extra=seam->guest;
        auto& host=seam->host;
        const auto edge=seam->edge;
        const double ratio=side(edge)?(q.y-extra.t)/extra.height():(q.x-extra.l)/extra.width();
        const double along=seam->first+ratio*(seam->last-seam->first);
        q=side(edge)?Point{edge==Edge::Left?host.l:host.r,along}:
                     Point{along,edge==Edge::Top?host.t:host.b};
        if(host==layout_.front) {
            const auto& a=layout_.face;
            q={a.l+(q.x-host.l)*a.width()/host.width(),a.t+(q.y-host.t)*a.height()/host.height()};
        }
    }
    if(onFront()) {
        auto& f=layout_.front; auto& a=layout_.face;
        q={a.l+(position.x-f.l)*a.width()/f.width(),a.t+(position.y-f.t)*a.height()/f.height()};
    }
    return {(q.x-r.l)/r.width(),(q.y-r.t)/r.height()};
}
void Preview::start(Point p) {
    previous_=p;state_.reset();crossings=0;blocked=false;
    auto& g=layout_;auto& r=g.rear;auto& f=g.front;auto& a=g.face;
    Point q{r.l+bound(p.x,0,.999999)*r.width(),r.t+bound(p.y,0,.999999)*r.height()};
    if(a.has(q)) {
        position={f.l+(q.x-a.l)*f.width()/a.width(),f.t+(q.y-a.t)*f.height()/a.height()};
    } else position=escape(g,q);
}
void Preview::drag(Point p) {
    auto d=p-previous_;previous_=p;
    Point increment{d.x*layout_.rear.width(),d.y*layout_.rear.height()};
    if(onFront()) {
        increment.x*=layout_.front.width()/layout_.face.width();
        increment.y*=layout_.front.height()/layout_.face.height();
    }
    step(increment);
}
void Preview::step(Point d) {
    auto out=advance(layout_,state_,position,d);
    position=out.position;crossings+=out.crossings;blocked=out.stopped;
}
Editor::Editor(Settings settings,Screens screens):draft(std::move(settings)),monitors(std::move(screens)) {}
Rect Editor::rear() const {auto s=findScreen(monitors,draft.rear);return s?s->area:Rect{0,0,1,1};}
Rect Editor::front() const {auto s=findScreen(monitors,draft.front);return s?s->area:Rect{0,0,1,1};}
Rect Editor::area(int id) const {return rectAt(draft.physical,id);}
void Editor::select(int id) {
    finish();cancelDrawing();
    layer=id>=Notebook && id<Extra+int(draft.physical.extra.size())?id:Notebook;
}
void Editor::cycleLayer() {select((layer+1)%(Extra+int(draft.physical.extra.size())));}
int Editor::hit(Point u,Point s) const {
    if(drawing) return Draw;
    auto a=selected();
    if(u.x<a.l-s.x || u.x>a.r+s.x || u.y<a.t-s.y || u.y>a.b+s.y) return Outside;
    int h=0;
    if(std::abs(u.x-a.l)<=s.x) h|=West;
    else if(std::abs(u.x-a.r)<=s.x) h|=East;
    if(std::abs(u.y-a.t)<=s.y) h|=North;
    else if(std::abs(u.y-a.b)<=s.y) h|=South;
    return h;
}
void Editor::remember(Selection item) {
    if(draft==item.settings) return;
    if(past_.size()>=96) past_.erase(past_.begin());
    past_.push_back(std::move(item));future_.clear();
}
void Editor::change(Settings next,int id) {
    finish();
    Selection old{draft,layer};
    draft=std::move(next);select(id==-1?layer:id);
    remember(std::move(old));
}
void Editor::begin(Point u,int h) {
    if(dragging()) finish();
    if(h==Outside || (h==Draw && !redrawing && draft.physical.extra.size()>=maxBlocks)) return;
    initial_=Selection{draft,layer};
    start_=u;handle_=h;
    if(h==Draw && redrawing) layer=Notebook;
    else if(h==Draw) {
        layer=Extra+int(draft.physical.extra.size());
        draft.physical.extra.push_back({u.x,u.y,u.x,u.y});
    }
}
void Editor::transfer(Rect r) {
    if(handle_!=Draw) {
        const auto screen=rear();
        constrain(r,{0,0,1,1},std::min(.2,4./screen.width()),std::min(.2,4./screen.height()),handle_);
    }
    if(layer==Notebook) draft.physical.notebook=r;
    else draft.physical.extra.at(size_t(layer-Extra))=r;
}
void Editor::track(Point u,bool free) {
    if(!initial_) return;
    auto& old=*initial_;
    auto a=rectAt(old.settings.physical,old.layer);
    auto m=rear();
    Point delta=u-start_;
    if(delta==Point{} && handle_!=Draw) {
        draft.physical=old.settings.physical;return;
    }
    auto r=a;
    if(handle_==Draw) {
        r={bound(std::min(start_.x,u.x),0,1),bound(std::min(start_.y,u.y),0,1),
           bound(std::max(start_.x,u.x),0,1),bound(std::max(start_.y,u.y),0,1)};
    } else {
        if(handle_==Pan || (handle_&West)) r.l+=delta.x;
        if(handle_==Pan || (handle_&East)) r.r+=delta.x;
        if(handle_==Pan || (handle_&North)) r.t+=delta.y;
        if(handle_==Pan || (handle_&South)) r.b+=delta.y;
    }
    if(draft.prefs.magnets && !free) {
        std::vector<double> xs{0,.5,1},ys{0,.5,1};
        for(int i=Notebook;i<Extra+int(old.settings.physical.extra.size());++i) {
            if(i==layer) continue;
            auto v=rectAt(old.settings.physical,i);
            xs.push_back(v.l);xs.push_back(v.r);ys.push_back(v.t);ys.push_back(v.b);
        }
        auto dx=12/m.width(),dy=12/m.height();
        if(handle_==Pan) {
            auto adjust=[](double lo,double hi,double tol,const std::vector<double>& targets) {
                double amount=0;
                for(double x:{lo,hi,(lo+hi)*.5}) {
                    auto off=snap(x,tol,targets)-x;
                    if(off!=0 && std::abs(off)<tol) {amount=off;tol=std::abs(off);}
                }
                return amount;
            };
            auto x=adjust(r.l,r.r,dx,xs),y=adjust(r.t,r.b,dy,ys);
            r={r.l+x,r.t+y,r.r+x,r.b+y};
        } else {
            if(handle_&West || handle_==Draw) r.l=snap(r.l,dx,xs);
            if(handle_&East || handle_==Draw) r.r=snap(r.r,dx,xs);
            if(handle_&North || handle_==Draw) r.t=snap(r.t,dy,ys);
            if(handle_&South || handle_==Draw) r.b=snap(r.b,dy,ys);
        }
    }
    transfer(r);
}
void Editor::finish(bool commit) {
    if(!initial_) return;
    if(handle_==Draw) {
        auto a=project(rear(),selected());
        if(a.width()<3 || a.height()<3) commit=false;
    }
    if(commit) remember(std::move(*initial_));
    else {draft=std::move(initial_->settings);layer=initial_->layer;}
    cancelDrawing();initial_.reset();handle_=Outside;
}
void Editor::nudge(int h,int dx,int dy) {
    cancelDrawing();begin({0,0},h);
    track({double(dx)/rear().width(),double(dy)/rear().height()},true);
    finish();
}
void Editor::erase() {
    if(layer<Extra) return;
    auto s=draft;
    s.physical.extra.erase(s.physical.extra.begin()+(layer-Extra));
    change(std::move(s),Notebook);
}
void Editor::switchScreen(bool back) {
    if(monitors.size()<2) return;
    Settings s=draft;
    auto& key=back?s.rear:s.front;
    auto& other=back?s.front:s.rear;
    size_t i=0;
    while(i<monitors.size() && monitors[i].id!=key) ++i;
    for(size_t count=0;count<monitors.size();++count) {
        i=(i+1)%monitors.size();
        if(monitors[i].id!=other) {key=monitors[i].id;break;}
        if(monitors.size()==2) {std::swap(key,other);break;}
    }
    s.signature=pairKey(s,monitors);
    std::erase_if(s.docks,[&](const Dock& d){return d.id==s.front || d.id==s.rear;});
    suggestDocks(s,monitors);
    change(std::move(s));
}
void Editor::restore() {
    auto s=draft;
    s.physical=Placement{};s.tuning=Tuning{};s.prefs=Preferences{};
    change(std::move(s),Notebook);
}
void Editor::undo() {
    finish(false);cancelDrawing();
    if(!past_.empty()) {
        future_.push_back({draft,layer});auto& prev=past_.back();
        draft=std::move(prev.settings);layer=prev.layer;past_.pop_back();
    }
}
void Editor::redo() {
    finish(false);cancelDrawing();
    if(!future_.empty()) {
        past_.push_back({draft,layer});auto& next=future_.back();
        draft=std::move(next.settings);layer=next.layer;future_.pop_back();
    }
}
} // namespace smb
