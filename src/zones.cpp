#include "zones.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace smb::zones {
namespace {
constexpr unsigned palette[]={0xf09bc9,0x80d7b5,0x8dbef6,0xe9ad71,0xb6a1ff,0x6cd8e0,0xff8f88,0x95c778};
bool ordered(Rect r) noexcept {
    return r.width()>0 && r.height()>0 && std::isfinite(r.width()) && std::isfinite(r.height());
}
double area(Rect a) noexcept {return std::max(0.,a.width())*std::max(0.,a.height());}
Point origin(Rect a) noexcept {return {a.l,a.t};}
Point fixedPoint(Rect r,Anchor anchor) noexcept {
    return {anchor==Anchor::Right || anchor==Anchor::LowerRight?r.r:r.l,
        anchor==Anchor::Bottom || anchor==Anchor::LowerRight?r.b:r.t};
}
void forget(Profile& p,unsigned id) {
    std::erase_if(p.rules,[&](auto& a){return a.zone==id;});
    std::erase_if(p.items,[&](auto& z){return z.id==id;});
}
bool full(Anchor a) noexcept {return a>=Anchor::LeftOf && a<Anchor::Count;}
}
Rect offset(Rect r,Point p) noexcept {return {r.l+p.x,r.t+p.y,r.r+p.x,r.b+p.y};}
Rect pixels(Rect r) noexcept {return {std::round(r.l),std::round(r.t),std::round(r.r),std::round(r.b)};}
Rect intersect(Rect a,Rect b) noexcept {
    return {std::max(a.l,b.l),std::max(a.t,b.t),std::min(a.r,b.r),std::min(a.b,b.b)};
}
Rect united(Rect a,Rect b) noexcept {
    return {std::min(a.l,b.l),std::min(a.t,b.t),std::max(a.r,b.r),std::max(a.b,b.b)};
}
Rect shellFrame(Rect v,Insets b) noexcept {return {v.l-b.left,v.t-b.top,v.r+b.right,v.b+b.bottom};}
bool usable(Rect r) noexcept {return ordered(r) && r.width()>=minWidth && r.height()>=minHeight;}
bool Surface::clear(Rect r) const noexcept {
    if(!ordered(r) || !work.includes(r) || !display.includes(r)) return false;
    for(auto h:holes) if(h.overlaps(r)) return false;
    return true;
}
bool Surface::covered(Point p) const noexcept {
    for(auto h:holes) if(h.has(p)) return true;
    return false;
}
Rect reference(const Surface& s,Anchor a) noexcept {
    auto w=s.work;
    if(!full(a)) return w;
    if(s.holes.empty()) return {};
    auto h=intersect(s.holes[0],w);
    if(!ordered(h)) return {};
    switch(a) {
        case Anchor::LeftOf:return {w.l,w.t,h.l,w.b};
        case Anchor::RightOf:return {h.r,w.t,w.r,w.b};
        case Anchor::Over:return {h.l,w.t,h.r,h.t};
        case Anchor::AboveAll:return {w.l,w.t,w.r,h.t};
        case Anchor::Under:return {h.l,h.b,h.r,w.b};
        case Anchor::LeftLow:return {w.l,h.t,h.l,w.b};
        case Anchor::RightLow:return {h.r,h.t,w.r,w.b};
        default:return {};
    }
}
Anchor preferred(const Surface& s,Rect r) noexcept {
    Anchor best=Anchor::Relative;
    double size=area(s.work)+1;
    for(unsigned k=unsigned(Anchor::LeftOf);k<unsigned(Anchor::Count);++k) {
        auto a=Anchor(k);auto box=reference(s,a);
        if(box.includes(r) && usable(box) && area(box)<size) {best=a;size=area(box);}
    }
    return best;
}
void bind(Zone& z,const Surface& s,Rect r,Anchor a) {
    auto box=reference(s,a);
    if(!ordered(box)) {a=Anchor::Relative;box=s.work;}
    z.anchor=a;
    z.pixels=offset(r,fixedPoint(s.work,a)*-1);
    z.unit=ordered(box)?normalize(box,r):Rect{};
}
Target resolve(const Zone& z,const Profile& p,const Desk& desk) noexcept {
    auto& s=desk.get(z.front,z.extra);
    if(!z.extra.empty() && s.display.width()<=0)return {{},{},Problem::Disconnected};
    auto r=offset(z.pixels,fixedPoint(s.work,z.anchor));
    if(p.adapt && !z.locked && (z.anchor==Anchor::Relative || full(z.anchor))) {
        auto ref=reference(s,z.anchor);
        if(!ordered(ref)) return {r,{},Problem::NoSpace};
        r=project(ref,z.unit);
        if(z.aspect && ordered(z.pixels) && ordered(r)) {
            auto c=r.centre();
            double k=std::min(r.width()/z.pixels.width(),r.height()/z.pixels.height());
            double w=z.pixels.width()*k*.5,h=z.pixels.height()*k*.5;
            r={c.x-w,c.y-h,c.x+w,c.y+h};
        }
    }
    r=pixels(r);
    if(!ordered(r) || !s.display.includes(r) || !s.work.includes(r)) return {r,{},Problem::Outside};
    if(!s.clear(r)) return {r,{},Problem::Hidden};
    auto leading=[&](double v,double b){return v==b?p.margin:p.gap/2;};
    auto trailing=[&](double v,double b){return v==b?p.margin:(p.gap+1)/2;};
    auto& work=s.work;
    Rect frame{r.l+leading(r.l,work.l),r.t+leading(r.t,work.t),
               r.r-trailing(r.r,work.r),r.b-trailing(r.b,work.b)};
    if(!usable(frame)) return {r,frame,Problem::Small};
    return {r,frame,Problem::Ok};
}
const Zone* lookup(const Profile& p,unsigned id) noexcept {
    for(auto& z:p.items) if(z.id==id) return &z;
    return nullptr;
}
Zone* lookup(Profile& p,unsigned id) noexcept {
    for(auto& z:p.items) if(z.id==id) return &z;
    return nullptr;
}
const Zone* at(const Profile& p,const Desk& d,Point point,bool onlyUsable,unsigned skip) noexcept {
    const Zone* best=nullptr;
    double size=std::numeric_limits<double>::infinity();
    for(auto& z:p.items) {
        if(z.id==skip) continue;
        auto a=resolve(z,p,d);
        if((!onlyUsable || a.valid()) && a.area.has(point) && area(a.area)<=size) {
            size=area(a.area);best=&z;
        }
    }
    return best;
}
int problems(const Profile& p,const Desk& d) noexcept {
    int n=0;for(auto& z:p.items) if(auto target=resolve(z,p,d);!target.valid() && target.problem!=Problem::Disconnected) ++n;return n;
}
unsigned nextId(const Profile& p) noexcept {
    unsigned max=0;
    for(auto& z:p.items) max=std::max(max,z.id);
    if(max<999999) return max+1;
    for(unsigned id=1;id<=limit;++id) if(!lookup(p,id)) return id;
    return 0;
}
unsigned add(Profile& p,const Desk& desk,bool front,Rect r,Anchor anchor,std::wstring name,unsigned ink,std::string_view extra) {
    if(p.items.size()>=limit || !usable(r)) return 0;
    Zone item;item.id=nextId(p);item.front=front;item.extra=extra;
    item.name=name.empty()?L"Zona "+std::to_wstring(item.id):std::move(name);
    item.color=ink?ink:palette[(item.id-1)%std::size(palette)];
    bind(item,desk.get(front,extra),pixels(r),anchor);
    if(!resolve(item,p,desk).valid()) return 0;
    p.items.push_back(std::move(item));return p.items.back().id;
}
Problem split(Profile& p,const Desk& d,unsigned id,bool across,double fraction) {
    auto* z=lookup(p,id);if(!z) return Problem::NoSelection;
    if(z->locked) return Problem::Locked;
    if(p.items.size()>=limit) return Problem::Full;
    auto a=resolve(*z,p,d);if(!a.valid()) return a.problem;
    if(!(fraction>0 && fraction<1)) return Problem::Small;
    auto first=a.area,second=a.area;
    if(across) first.r=second.l=std::round(a.area.l+a.area.width()*fraction);
    else first.b=second.t=std::round(a.area.t+a.area.height()*fraction);
    auto candidate=*z;candidate.aspect=false;
    bind(candidate,d.get(z->front,z->extra),first,z->anchor);
    if(!resolve(candidate,p,d).valid())return Problem::Small;
    if(!add(p,d,z->front,second,z->anchor,{},0,z->extra))return Problem::Small;
    *lookup(p,id)=std::move(candidate);return Problem::Ok;
}
Problem merge(Profile& p,const Desk& d,unsigned id,unsigned other) {
    auto* a=lookup(p,id);auto* b=lookup(p,other);
    if(!a || !b || a==b) return Problem::NoSelection;
    if(a->locked || b->locked) return Problem::Locked;
    if(a->front!=b->front || a->extra!=b->extra) return Problem::Incompatible;
    auto x=resolve(*a,p,d),y=resolve(*b,p,d);
    if(!x.valid() || !y.valid()) return Problem::Incompatible;
    auto r=united(x.area,y.area);
    bool aligned=(x.area.l==y.area.l && x.area.r==y.area.r) || (x.area.t==y.area.t && x.area.b==y.area.b);
    if(!aligned || area(r)>area(x.area)+area(y.area)+1.) return Problem::Incompatible;
    auto& s=d.get(a->front,a->extra);
    if(!s.clear(r)) return Problem::Hidden;
    a->aspect=false;bind(*a,s,r,a->anchor==b->anchor?a->anchor:preferred(s,r));
    for(auto& rule:p.rules) if(rule.zone==other) rule.zone=id;
    forget(p,other);return Problem::Ok;
}
Problem remove(Profile& p,unsigned id) {
    auto* z=lookup(p,id);if(!z) return Problem::NoSelection;
    if(z->locked) return Problem::Locked;
    forget(p,id);return Problem::Ok;
}
Problem duplicate(Profile& p,const Desk& d,unsigned id,unsigned& created) {
    auto* z=lookup(p,id);if(!z) return Problem::NoSelection;
    if(p.items.size()>=limit) return Problem::Full;
    auto target=resolve(*z,p,d);
    if(!target.valid())return target.problem;
    auto& s=d.get(z->front,z->extra);
    auto src=target.area;
    // Try adjacent cells before reducing a copy to fit free space.
    auto fits=[&](Rect r) {
        if(!s.clear(r))return false;
        for(auto& existing:p.items) if(existing.front==z->front && existing.extra==z->extra && resolve(existing,p,d).area.overlaps(r)) return false;
        return true;
    };
    auto accept=[&](Rect r) {
        std::wstring name=z->name.substr(0,31)+L" (cópia)";
        auto copy=add(p,d,z->front,r,preferred(s,r),name,z->color,z->extra);
        if(copy) created=copy;
        return copy!=0;
    };
    for(Point delta:std::array<Point,4>{{{src.width(),0},{0,src.height()},{-src.width(),0},{0,-src.height()}}}) {
        auto r=offset(src,delta);if(fits(r) && accept(r))return Problem::Ok;
    }
    for(double scale:{1.,.75,.5,.33}) {
        auto w=std::round(src.width()*scale),h=std::round(src.height()*scale);
        if(w<minWidth || h<minHeight) break;
        std::vector<double> xs{s.work.l},ys{s.work.t};
        for(auto r:s.holes){xs.push_back(r.r);ys.push_back(r.b);}
        for(auto& e:p.items) if(e.front==z->front && e.extra==z->extra) {
            auto r=resolve(e,p,d).area;xs.push_back(r.r);ys.push_back(r.b);
        }
        for(double x:xs)for(double y:ys) {
            Rect r{x,y,x+w,y+h};if(fits(r) && accept(r)) return Problem::Ok;
        }
    }
    // A filled desktop can still duplicate a zone by dividing its own space.
    if(!z->locked) {
        bool wide=src.width()/minWidth>=src.height()/minHeight;
        auto name=z->name.substr(0,31)+L" (cópia)";
        auto ink=z->color;
        if(split(p,d,id,wide)==Problem::Ok || split(p,d,id,!wide)==Problem::Ok) {
            auto& item=p.items.back();created=item.id;item.name=std::move(name);item.color=ink;
            return Problem::Ok;
        }
    }
    return Problem::NoSpace;
}
Problem distribute(Profile& p,const Desk& d,const std::vector<unsigned>& ids,bool across) {
    if(ids.size()<2 || ids.size()>limit)return Problem::NoSelection;
    auto* first=lookup(p,ids.front());if(!first) return Problem::NoSelection;
    auto& s=d.get(first->front,first->extra);auto bounds=resolve(*first,p,d).area;
    std::vector<unsigned> order;
    for(auto id:ids) {
        auto* z=lookup(p,id);
        if(!z || z->front!=first->front || z->extra!=first->extra || std::find(order.begin(),order.end(),id)!=order.end())
            return Problem::Incompatible;
        if(z->locked) return Problem::Locked;
        auto a=resolve(*z,p,d);
        if(!a.valid())return a.problem;
        order.push_back(id);bounds=united(bounds,a.area);
    }
    if(!s.clear(bounds))return Problem::Hidden;
    auto centre=[&](unsigned id) {auto q=resolve(*lookup(p,id),p,d).area.centre();return across?q.x:q.y;};
    std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return centre(a)<centre(b);});
    Profile draft=p;
    auto cut=[&](size_t i){double k=double(i)/double(order.size());
        return std::round(across?bounds.l+k*bounds.width():bounds.t+k*bounds.height());};
    for(size_t i=0;i<order.size();++i) {
        auto* z=lookup(draft,order[i]);auto r=bounds;
        if(across){r.l=cut(i);r.r=cut(i+1);}else{r.t=cut(i);r.b=cut(i+1);}
        z->aspect=false;bind(*z,s,r,preferred(s,r));
        if(!resolve(*z,draft,d).valid())return Problem::Small;
    }
    p=std::move(draft);return Problem::Ok;
}
void preset(Profile& p,const Desk& d,bool front,Preset kind,std::string_view extra) {
    auto& s=d.get(front,extra);
    std::vector<unsigned> erase;
    for(auto& z:p.items) if(z.front==front && z.extra==extra && !z.locked)erase.push_back(z.id);
    for(unsigned id:erase)forget(p,id);
    if(kind==Preset::Empty)return;
    auto offer=[&](Rect r,Anchor a,std::wstring name) {
        if(!usable(r))return;
        for(auto& z:p.items) if(z.front==front && z.extra==extra && z.locked && resolve(z,p,d).area.overlaps(r))return;
        add(p,d,front,r,a,std::move(name),0,extra);
    };
    auto unit=[&](Anchor a,const wchar_t* name){offer(reference(s,a),a,name);};
    if(!front && !s.holes.empty()) {
        if(kind==Preset::Header) {
            unit(Anchor::AboveAll,L"Faixa superior");unit(Anchor::LeftLow,L"Esquerda");unit(Anchor::RightLow,L"Direita");
        } else {
            unit(Anchor::LeftOf,L"Esquerda");unit(Anchor::Over,L"Acima do notebook");unit(Anchor::RightOf,L"Direita");
        }
        unit(Anchor::Under,L"Abaixo do notebook");
    } else offer(s.work,Anchor::Relative,extra.empty()?L"Notebook":L"Tela extra");
    if(kind==Preset::Halves || kind==Preset::Thirds) {
        std::vector<unsigned> initial;
        for(auto& z:p.items)if(z.front==front && z.extra==extra && !z.locked)initial.push_back(z.id);
        for(auto id:initial) {
            auto r=resolve(*lookup(p,id),p,d).area;
            bool across=r.width()>=r.height();
            if(kind==Preset::Halves) split(p,d,id,across);
            else {
                auto draft=p;
                if(split(draft,d,id,across,1./3)==Problem::Ok &&
                   split(draft,d,draft.items.back().id,across)==Problem::Ok) p=std::move(draft);
            }
        }
    }
}
void changeAdaptation(Profile& p,const Desk& d,bool enabled) {
    if(enabled==p.adapt) return;
    for(auto& z:p.items) {
        auto t=resolve(z,p,d);
        if(t.valid() && !z.locked) bind(z,d.get(z.front,z.extra),t.area,z.anchor);
    }
    p.adapt=enabled;
}
Rect magnet(const Profile& p,const Desk& d,bool front,unsigned id,Rect r,int h,double radius,std::string_view extra) {
    auto& s=d.get(front,extra);
    double bx=radius,by=radius,dx=0,dy=0;
    auto axis=[](double value,double candidate,double& best,double& delta) {
        double v=candidate-value;
        if(std::abs(v)<best){delta=v;best=std::abs(v);}
    };
    auto consider=[&](Rect a) {
        for(auto x:{a.l,a.r}) {
            if(h==0 || (h&1))axis(r.l,x,bx,dx);
            if(h==0 || (h&4))axis(r.r,x,bx,dx);
        }
        for(auto y:{a.t,a.b}) {
            if(h==0 || (h&2))axis(r.t,y,by,dy);
            if(h==0 || (h&8))axis(r.b,y,by,dy);
        }
    };
    consider(s.work);
    for(auto a:s.holes)consider(a);
    for(auto& z:p.items)if(z.id!=id && z.front==front && z.extra==extra)consider(resolve(z,p,d).area);
    if(!h)return offset(r,{dx,dy});
    if(h&1) r.l+=dx;
    if(h&2) r.t+=dy;
    if(h&4) r.r+=dx;
    if(h&8) r.b+=dy;
    return r;
}
std::wstring_view problemText(Problem e) {
    switch(e) {
        case Problem::Disconnected:return L"Tela desconectada. A zona fica guardada.";
        case Problem::Outside:return L"Fora da área de trabalho. Ajuste os limites.";
        case Problem::Hidden:return L"A área cruza o notebook ou outro bloqueio.";
        case Problem::Small:return L"A área ficou pequena. Amplie a zona ou diminua o espaçamento.";
        case Problem::NoSpace:return L"Não há espaço livre para este ajuste.";
        case Problem::NoSelection:return L"Selecione uma zona. Use Ctrl + clique para selecionar várias.";
        case Problem::Locked:return L"Desbloqueie a zona para editar.";
        case Problem::Full:return L"Limite de 32 zonas neste perfil.";
        case Problem::Incompatible:return L"Selecione zonas vizinhas que juntas formem um retângulo.";
        default:return L"";
    }
}
std::wstring_view anchorText(Anchor a) {
    constexpr std::wstring_view names[]={L"Proporcional à tela",L"Fixa no canto superior esquerdo",
        L"Fixa no canto superior direito",L"Fixa no canto inferior esquerdo",L"Fixa no canto inferior direito",
        L"À esquerda do notebook",L"Acima do notebook",L"À direita do notebook",L"Toda a largura acima",
        L"Abaixo do notebook",L"Inferior esquerda",L"Inferior direita"};
    return a<Anchor::Count?names[unsigned(a)]:L"";
}
std::wstring_view modifierText(Modifier key) {
    switch(key){
        case Modifier::Shift:return L"Shift";
        case Modifier::Ctrl:return L"Ctrl";
        case Modifier::Alt:return L"Alt";
        default:return L"Sem tecla";
    }
}
} // namespace smb::zones
