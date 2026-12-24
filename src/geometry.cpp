#include "geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace smb {
namespace {
constexpr double epsilon=.000001;
constexpr double infinity=std::numeric_limits<double>::infinity();
bool finite(Point p) { return std::isfinite(p.x) && std::isfinite(p.y); }
bool valid(Rect r, double n) {
    return finite({r.l,r.t}) && finite({r.r,r.b}) && r.width()>=n && r.height()>=n;
}
double inner(double v,double lo,double hi) { return std::clamp(v,lo+epsilon,hi-epsilon); }
Point inside(Rect r,Point p) { return {inner(p.x,r.l,r.r),inner(p.y,r.t,r.b)}; }
Rect pixels(Rect host, Rect normalized) {
    auto a=project(host,normalized);
    // Stable integer limits despite JSON number conversion.
    return {std::floor(a.l+epsilon),std::floor(a.t+epsilon),
            std::ceil(a.r-epsilon),std::ceil(a.b-epsilon)};
}
template<class F> void blocks(const Layout& g,F f) {
    f(g.frame,true);
    if (g.baseOn) f(g.base,false);
    for (Rect r:g.extra) f(r,false);
}

struct Hit {
    double time=infinity;
    Edge edge=Edge::None;
    bool bridge=false;
    bool barrier=false;
};
void take(Hit& best, double time, Edge e, bool bridge, bool barrier) {
    if (!(time>=0 && time<=1)) return;
    // Opaque obstacles always win simultaneous hits. Then prefer the top edge.
    if (time<best.time || (time==best.time &&
        ((!bridge && best.bridge) || (bridge==best.bridge && e==Edge::Top))))
        best={time,e,bridge,barrier};
}
Hit outer(Rect r,Point p,Point d,bool front) {
    Hit h;
    if (d.x<0) take(h,(r.l-p.x)/d.x,Edge::Left,front,false);
    if (d.x>0) take(h,(r.r-p.x)/d.x,Edge::Right,front,false);
    if (d.y<0) take(h,(r.t-p.y)/d.y,Edge::Top,front,false);
    if (d.y>0) take(h,(r.b-p.y)/d.y,Edge::Bottom,false,false);
    return h;
}
// Slab intersection. A tangent touching just one corner has zero overlap.
void sweep(Hit& best,Rect r,Point p,Point d,bool bridge) {
    if ((!d.x && (p.x<r.l || p.x>=r.r)) || (!d.y && (p.y<r.t || p.y>=r.b))) return;
    const auto x1=d.x?((d.x>0?r.l:r.r)-p.x)/d.x:-infinity;
    const auto y1=d.y?((d.y>0?r.t:r.b)-p.y)/d.y:-infinity;
    const auto x2=d.x?((d.x>0?r.r:r.l)-p.x)/d.x:infinity;
    const auto y2=d.y?((d.y>0?r.b:r.t)-p.y)/d.y:infinity;
    const auto in=std::max(x1,y1);
    if (in>=std::min(x2,y2)) return;
    Edge edge=y1>=x1 ? (d.y>0?Edge::Top:Edge::Bottom) :
                        (d.x>0?Edge::Left:Edge::Right);
    take(best,in,edge,bridge,true);
}
bool bridgeAt(const Layout& g,Hit h,Point q,bool fromFront) {
    if (!h.bridge || index(h.edge)>=3 || !g.tuning.portals[index(h.edge)]) return false;
    if (fromFront) return true;
    if (side(h.edge)) return q.y>=g.face.t && q.y<=g.face.b;
    return q.x>=g.face.l && q.x<=g.face.r;
}
Point landing(const Layout& g,Edge e,Point q,bool fromFront) {
    Rect a=fromFront ? g.front : g.face, b=fromFront ? g.face : g.front;
    if (side(e)) {
        auto y=b.t+(q.y-a.t)*b.height()/a.height();
        bool left=e==Edge::Left;
        auto x=fromFront?(left?g.frame.l-epsilon:g.frame.r+epsilon):
                          (left?g.front.l+epsilon:g.front.r-epsilon);
        return {x,inner(y,b.t,b.b)};
    }
    auto x=b.l+(q.x-a.l)*b.width()/a.width();
    return {inner(x,b.l,b.r),fromFront?g.frame.t-epsilon:g.front.t+epsilon};
}
} // namespace

Rect project(Rect h,Rect n) {
    return {h.l+n.l*h.width(),h.t+n.t*h.height(),h.l+n.r*h.width(),h.t+n.b*h.height()};
}
Rect normalize(Rect h,Rect a) {
    return {(a.l-h.l)/h.width(),(a.t-h.t)/h.height(),(a.r-h.l)/h.width(),(a.b-h.t)/h.height()};
}
Layout makeLayout(Rect rear,Rect front,const Calibration& c,const Tuning& t) {
    Layout g{rear,front,pixels(rear,c.face),pixels(rear,c.frame),pixels(rear,c.base),c.baseOn,{},t,{}};
    for (auto r:c.extra) g.extra.push_back(pixels(rear,r));
    return g;
}
Issue validate(Rect rear,Rect front,const Calibration& c,const Tuning& t) {
    if (!valid(rear,32) || !valid(front,32) || rear.overlaps(front)) return Issue::Screen;
    if (!(t.speed>=.25 && t.speed<=4 && t.threshold>=0 && t.threshold<=16 &&
          t.hysteresis>=0 && t.hysteresis<=24)) return Issue::Parameters;
    auto ok=[&](Rect r) {
        return valid(r,0) && Rect{0,0,1,1}.includes(r) && valid(project(rear,r),2);
    };
    if (!ok(c.face) || !ok(c.frame) || !ok(c.base) || c.extra.size()>maxBlocks ||
        !std::all_of(c.extra.begin(),c.extra.end(),ok)) return Issue::Rectangle;
    if (!c.frame.includes(c.face)) return Issue::Containment;
    auto g=makeLayout(rear,front,c,t);
    auto a=g.frame, b=g.face;
    const Rect exits[3]={{a.l-1,b.t,a.l,b.b},{a.r,b.t,a.r+1,b.b},{b.l,a.t-1,b.r,a.t}};
    for (int i=0;i<3;++i) {
        if (!t.portals[i]) continue;
        if (!rear.includes(exits[i])) return Issue::Portal;
        if (c.baseOn && g.base.overlaps(exits[i])) return Issue::Block;
        for (auto r:g.extra) if (r.overlaps(exits[i])) return Issue::Block;
    }
    // An escape point must exist even if all portals are disabled.
    if (!g.visible(escape(g,rear.centre()))) return Issue::Block;
    return Issue::Ok;
}
bool Layout::hidden(Point p) const {
    if (!rear.has(p)) return false;
    if (frame.has(p) || (baseOn && base.has(p))) return true;
    for (auto r:extra) if (r.has(p)) return true;
    return false;
}
const Seam* Layout::guestAt(Point p) const noexcept {
    for(const auto& seam:seams)if(seam.guest.has(p))return &seam;
    return nullptr;
}
bool Layout::visible(Point p) const {
    return front.has(p) || (rear.has(p) && !hidden(p)) || guestAt(p);
}

Point escape(const Layout& g,Point p) noexcept {
    if (!g.hidden(p)) return p;
    // A union of axis-aligned rectangles can have a nearest free point at
    // a corner belonging to two DIFFERENT rectangles. Check the finite grid.
    constexpr auto cap=1+2*(maxBlocks+2);
    std::array<double,cap> xs{},ys{};
    xs[0]=p.x; ys[0]=p.y;
    size_t n=1;
    blocks(g,[&](Rect r,bool){
        if(n+1>=cap) return;
        xs[n]=r.l-.5; ys[n++]=r.t-.5;
        xs[n]=r.r+.5; ys[n++]=r.b+.5;
    });
    auto best=p;
    auto distance=infinity;
    for (size_t i=0;i<n;++i) for(size_t j=0;j<n;++j) {
        Point q{xs[i],ys[j]};
        auto d=q-p;
        double score=d.x*d.x+d.y*d.y;
        if (score<distance && g.rear.has(q) && !g.hidden(q)) { distance=score;best=q; }
    }
    return best;
}

Result move(const Layout& g,Motion& s,Point p,Point d) noexcept {
    Result out{p};
    const Seam* guest=g.guestAt(p);
    if (!finite(p) || !finite(d) || (!g.front.has(p) && !g.rear.has(p) && !guest)) {
        s.reset(); return out;
    }
    if (g.hidden(p)) { s.reset();return {escape(g,p),Edge::None,0,true,true}; }
    bool front=g.front.has(p);
    if (s.lockOnFront!=front) { s.reset(); s.lockOnFront=front; }
    for (int step=0;step<12;++step) {
        const Rect host=guest?guest->guest:front?g.front:g.rear;
        auto h=outer(host,p,d,front);
        if (!front && !guest) blocks(g,[&](Rect r,bool bridge){sweep(h,r,p,d,bridge);});
        if (h.edge==Edge::None) {
            p=p+d;
            s.travelled+=std::max(std::abs(d.x),std::abs(d.y));
            if (s.travelled>=g.tuning.hysteresis) s.lock=Edge::None;
            if (!out.stopped && (d.x || d.y)) {s.pressure=0;s.pressing=Edge::None;}
            break;
        }
        out.adjusted=true;
        Point q=p+d*h.time, rest=d*(1-h.time);
        s.travelled+=std::max(std::abs(q.x-p.x),std::abs(q.y-p.y));
        if (s.travelled>=g.tuning.hysteresis) s.lock=Edge::None;
        // An explicit outer seam has priority over a Windows neighbour and
        // over the default notebook exit, never over an earlier obstruction.
        const Seam* seam=nullptr;
        const bool lateral=side(h.edge);
        const double along=lateral?q.y:q.x;
        if(!h.barrier) {
            if(guest) {
                if(h.edge==opposite(guest->edge))seam=guest;
            } else for(const auto& link:g.seams) {
                if(link.edge==h.edge && link.host==host && along>=link.first &&
                   (along<link.last || (along==link.last && along==(lateral?host.b:host.r)))) {
                    seam=&link;break;
                }
            }
        }
        if(seam) {
            const Rect dest=guest?seam->host:seam->guest;
            const double start=lateral?seam->guest.t:seam->guest.l;
            const double length=lateral?seam->guest.height():seam->guest.width();
            const double span=seam->last-seam->first;
            const double ratio=guest?span/length:length/span;
            const double at=guest?seam->first+(along-start)*ratio:start+(along-seam->first)*ratio;
            const auto lo=guest?seam->first:start,hi=guest?seam->last:start+length;
            Point landingPoint=lateral?
                Point{h.edge==Edge::Left?dest.r-epsilon:dest.l+epsilon,inner(at,lo,hi)}:
                Point{inner(at,lo,hi),h.edge==Edge::Top?dest.b-epsilon:dest.t+epsilon};
            if(s.pressing!=h.edge){s.pressure=0;s.pressing=h.edge;}
            double required=g.tuning.threshold;
            if(s.lock==h.edge)required=std::max(required,g.tuning.hysteresis);
            auto& normal=lateral?rest.x:rest.y;
            const double power=std::abs(normal),needed=std::max(0.,required-s.pressure);
            s.pressure+=power;
            if(power>0 && power>=needed && g.visible(landingPoint)) {
                normal=std::copysign(power-needed,normal);
                (lateral?rest.y:rest.x)*=ratio;
                guest=guest?nullptr:seam;
                front=dest==g.front;p=landingPoint;d=rest;
                s={opposite(h.edge),Edge::None,0,0,front};
                out.portal=h.edge;++out.crossings;
                continue;
            }
        } else if (bridgeAt(g,h,q,front)) {
            if (s.pressing!=h.edge) { s.pressure=0;s.pressing=h.edge; }
            double required=g.tuning.threshold;
            if (s.lock==h.edge) required=std::max(required,g.tuning.hysteresis);
            double power=std::abs(side(h.edge)?rest.x:rest.y);
            double needed=std::max(0.,required-s.pressure);
            s.pressure+=power;
            if (power>=needed && power>0) {
                Point dest=landing(g,h.edge,q,front);
                if (g.visible(dest)) {
                    // Keep tangential travel. Only the normal pressure is consumed.
                    auto& normal=side(h.edge)?rest.x:rest.y;
                    normal=std::copysign(power-needed,normal);
                    auto kx=g.face.width()/g.front.width()*g.tuning.speed;
                    auto ky=g.face.height()/g.front.height()*g.tuning.speed;
                    d=front?Point{rest.x*kx,rest.y*ky}:Point{rest.x/kx,rest.y/ky};
                    front=!front;
                    p=dest;
                    s={h.edge,Edge::None,0,0,front};
                    ++out.crossings;
                    out.portal=h.edge;
                    continue;
                }
            }
        } else { s.pressure=0;s.pressing=Edge::None; }
        out.stopped=true;
        // Slide on a dead edge; do not accidentally enter the native desktop seam.
        if (side(h.edge)) { q.x-=std::copysign(epsilon,d.x);rest.x=0; }
        else { q.y-=std::copysign(epsilon,d.y);rest.y=0; }
        p=inside(host,q);
        if (g.hidden(p)) p=escape(g,p);
        d=rest;
        if (d.x==0 && d.y==0) break;
    }
    out.position=inside(guest?guest->guest:front?g.front:g.rear,p);
    if (g.hidden(out.position)) {
        out.position=escape(g,out.position);out.adjusted=out.stopped=true;
    }
    return out;
}
Result advance(const Layout& g,Motion& state,Point origin,Point nativeDelta) noexcept {
    auto scale=g.rear.has(origin)?g.tuning.speed:1.;
    auto r=move(g,state,origin,nativeDelta*scale);
    if(scale!=1.) {
        Point natural=origin+nativeDelta;
        r.adjusted=r.adjusted || std::floor(r.position.x)!=std::floor(natural.x) ||
                                  std::floor(r.position.y)!=std::floor(natural.y);
    }
    return r;
}
} // namespace smb
