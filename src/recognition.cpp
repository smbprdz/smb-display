#include "recognition.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <windows.h>
#include <dwmapi.h>

namespace smb::zones {
namespace {
constexpr size_t maxFrames=128;
BOOL CALLBACK collect(HWND w,LPARAM param) noexcept {
    auto& frames=*reinterpret_cast<std::vector<Rect>*>(param);
    if(frames.size()>=maxFrames || !IsWindowVisible(w) || IsIconic(w) ||
       GetWindow(w,GW_OWNER) || w==GetShellWindow() || w==GetDesktopWindow())return TRUE;
    DWORD pid{};GetWindowThreadProcessId(w,&pid);
    if(!pid || pid==GetCurrentProcessId())return TRUE;
    const auto ex=GetWindowLongPtrW(w,GWL_EXSTYLE),style=GetWindowLongPtrW(w,GWL_STYLE);
    if((ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT)) || (style&WS_CHILD) ||
       (!(style&(WS_CAPTION|WS_THICKFRAME)) && !(ex&WS_EX_APPWINDOW)))return TRUE;
    DWORD hidden{};RECT bounds{};
    if(FAILED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&hidden,sizeof(hidden))) || hidden ||
       FAILED(DwmGetWindowAttribute(w,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))))return TRUE;
    Rect r{double(bounds.left),double(bounds.top),double(bounds.right),double(bounds.bottom)};
    if(usable(r))frames.push_back(r); // capacity reserved before entering EnumWindows
    return TRUE;
}
double sizeOf(Rect a) {return std::max(0.,a.width())*std::max(0.,a.height());}
bool close(Rect a,Rect b,double tolerance=3) {
    return std::max({std::abs(a.l-b.l),std::abs(a.t-b.t),std::abs(a.r-b.r),std::abs(a.b-b.b)})<=tolerance;
}
// Subtract the union of windows above a candidate. A background maximized
// window must not turn a tiled screen into one large catch-all zone.
double uncovered(Rect r,const std::vector<Rect>& above) {
    std::vector<double> xs{r.l,r.r};
    for(auto a:above)if(a.overlaps(r)) {
        xs.push_back(std::max(a.l,r.l));xs.push_back(std::min(a.r,r.r));
    }
    std::sort(xs.begin(),xs.end());
    double result=0;
    std::vector<std::pair<double,double>> intervals;
    for(size_t i=1;i<xs.size();++i) {
        if(xs[i]==xs[i-1])continue;
        intervals.clear();
        for(auto a:above)if(a.l<xs[i] && a.r>xs[i-1] && a.b>r.t && a.t<r.b)
            intervals.emplace_back(std::max(a.t,r.t),std::min(a.b,r.b));
        std::sort(intervals.begin(),intervals.end());
        double y=r.t,free=0;
        for(auto [start,end]:intervals){free+=std::max(0.,start-y);y=std::max(y,end);}
        result+=(free+r.b-y)*(xs[i]-xs[i-1]);
    }
    return result;
}
Rect expand(Rect r,Rect w,const Profile& p) {
    // Invert resolve() so Shift reproduces the visible frame, not a second
    // round of gaps and margins. Accept a few pixels of terminal grid drift.
    const double lead=p.gap/2,trail=(p.gap+1)/2,edge=p.margin+3.;
    return pixels({r.l-w.l<=edge?w.l:std::max(w.l,r.l-lead),
                   r.t-w.t<=edge?w.t:std::max(w.t,r.t-lead),
                   w.r-r.r<=edge?w.r:std::min(w.r,r.r+trail),
                   w.b-r.b<=edge?w.b:std::min(w.b,r.b+trail)});
}
struct Frame {Rect visible,outer;bool front;std::string extra;};
std::vector<Frame> filter(const Desk& desk,const Profile& p,const std::vector<Rect>& frames) {
    std::vector<Frame> result;
    std::vector<Rect> above;
    for(size_t i=0;i<std::min(frames.size(),maxFrames);++i) {
        auto r=frames[i];
        if(!usable(r) || !std::isfinite(sizeOf(r)))continue;
        auto consider=[&](const Surface& surface,bool front,const std::string& extra) {
            if(!surface.display.has(r.centre()))return false;
            const auto w=surface.work;
            auto visible=intersect(w,r);
            if(!usable(visible) || sizeOf(visible)<.85*sizeOf(r))return true;
            const bool readable=uncovered(visible,above)>=.55*sizeOf(visible);
            above.push_back(visible);
            if(readable)result.push_back({visible,expand(visible,w,p),front,extra});
            return true;
        };
        if(consider(desk.get(false),false,{}) || consider(desk.get(true),true,{}))continue;
        for(const auto& entry:desk.extras)if(consider(entry.second,true,entry.first))break;
    }
    return result;
}
// An opening must be bounded by two substantial bottom windows and a
// continuous lintel. Refuse competing openings or a window in the gap.
std::optional<Rect> infer(const Surface& rear,const std::vector<Frame>& list) {
    const Rect w=rear.work;
    const double width=w.width(),height=w.height();
    auto lower=[&](const Frame& a) {
        return !a.front && a.outer.b>=w.b-.08*height && a.outer.height()>=.18*height;
    };
    std::optional<Rect> result;
    for(auto& left:list)if(lower(left))for(auto& right:list)if(lower(right)) {
        const double l=left.outer.r,r=right.outer.l;
        if(r-l<width*.16 || r-l>width*.78 || l<w.l+width*.05 || r>w.r-width*.05 ||
           l>w.l+width*.65 || r<w.l+width*.35)continue;
        for(auto& top:list) {
            auto t=top.outer.b;
            if(top.front || t<w.t+height*.16 || t>w.t+height*.82 || top.outer.height()<height*.12 ||
               top.outer.l>l+3 || top.outer.r<=l ||
               std::max(left.outer.t,right.outer.t)>t+.18*height)continue;
            // Two or more tiled windows can share the top boundary. Only
            // bridge small rounding gaps along a single aligned row.
            double covered=top.outer.r;
            for(size_t pass=0;covered<r-3 && pass<list.size();++pass) {
                const auto start=covered;
                for(auto& part:list) {
                    if(part.front || std::abs(part.outer.b-t)>4 || part.outer.height()<height*.12)continue;
                    if(part.outer.l<=covered+4)covered=std::max(covered,part.outer.r);
                }
                if(covered<=start)break;
            }
            if(covered<r-3)continue;
            Rect gap{l,t,r,rear.display.b};
            if(gap.width()/gap.height()<.72 || gap.width()/gap.height()>3.4)continue;
            bool occupied=false;
            for(auto& a:list)if(!a.front && a.visible.overlaps(gap)){occupied=true;break;}
            if(occupied)continue;
            if(result && !close(*result,gap,6))return std::nullopt;
            result=gap;
        }
    }
    return result;
}
} // namespace

std::vector<Rect> openFrames() {
    std::vector<Rect> frames;frames.reserve(maxFrames);
    if(!EnumWindows(collect,reinterpret_cast<LPARAM>(&frames)))throw std::runtime_error("Cannot enumerate windows");
    return frames;
}
std::wstring Recognition::summary() const {
    if(!count())return L"Nenhuma janela adequada. Abra as janelas na mesa e tente de novo.";
    return std::to_wstring(count())+(count()==1?L" janela. ":L" janelas. ")+
        (inferred?L"Vão do notebook reconhecido. ":L"Posição do notebook mantida. ")+
        L"Revise antes de salvar.";
}
Recognition recognize(Settings& setup,Book& book,const Screens& screens,const std::vector<Rect>& frames) {
    Recognition report;
    if(issue(setup,screens)!=Issue::Ok || book.others.size()+1>=maxDesks)return report;
    Settings proposed=setup;
    auto desk=workspace(setup,screens);
    auto candidates=filter(desk,book.profile(),frames);
    if(auto gap=infer(desk.get(false),candidates)) {
        if(!close(*gap,desk.get(false).holes.front()))
            proposed.physical.notebook=normalize(desk.get(false).display,*gap);
        if(issue(proposed,screens)==Issue::Ok) {
            auto nextDesk=workspace(proposed,screens);
            bool blocked=false;
            for(const auto& profile:book.layouts)for(const auto& z:profile.items)
                if(z.locked && resolve(z,profile,desk).valid() && !resolve(z,profile,nextDesk).valid())blocked=true;
            if(!blocked){report.inferred=true;desk=std::move(nextDesk);}
        }
        if(!report.inferred)proposed=setup;
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](const Frame& a,const Frame& b) {
        if(a.front!=b.front)return !a.front;
        if(a.extra!=b.extra)return a.extra<b.extra;
        return a.outer.t!=b.outer.t?a.outer.t<b.outer.t:a.outer.l<b.outer.l;
    });
    Profile detected=book.profile();
    detected.items.clear();detected.rules.clear();
    detected.reflow=false;detected.remember=false;detected.enabled=true;detected.modifier=Modifier::Shift;
    // Keep numbers, colours and names of matching zones, and all locked
    // zones. Keep the original surface if nothing useful is visible there.
    std::vector<bool> used(candidates.size());
    auto count=[&](const Frame& f) {
        if(!f.extra.empty())++report.extras;
        else if(f.front)++report.front;
        else ++report.rear;
    };
    for(auto& z:book.profile().items) {
        auto t=resolve(z,detected,desk);
        bool matched=false;
        for(size_t i=0;t.valid() && i<candidates.size();++i) {
            auto& f=candidates[i];
            if(!used[i] && f.front==z.front && f.extra==z.extra && close(t.frame,f.visible,4)) {
                used[i]=matched=true;count(f);break;
            }
        }
        if(z.locked || matched) {
            detected.items.push_back(z);
            if(!z.locked && z.name==L"Zona "+std::to_wstring(z.id))
                detected.items.back().name=L"Zona "+std::to_wstring(detected.items.size());
        }
    }
    for(size_t i=0;i<candidates.size();++i) {
        if(used[i])continue;
        const auto& f=candidates[i];auto& surface=desk.get(f.front,f.extra);
        Rect area=f.outer;
        for(auto hole:surface.holes) {
            if(f.visible.overlaps(hole))continue;
            if(f.visible.r<=hole.l)area.r=std::min(area.r,hole.l);
            if(f.visible.l>=hole.r)area.l=std::max(area.l,hole.r);
            if(f.visible.b<=hole.t)area.b=std::min(area.b,hole.t);
            if(f.visible.t>=hole.b)area.t=std::max(area.t,hole.b);
        }
        auto label=L"Zona "+std::to_wstring(detected.items.size()+1);
        if(add(detected,desk,f.front,area,preferred(surface,area),std::move(label),0,f.extra)) {
            count(f);used[i]=true;
        } else ++report.skipped;
    }
    if(!report.count()){report.inferred=false;return report;}
    auto populated=[&](const Zone& z) {
        for(size_t i=0;i<candidates.size();++i)
            if(used[i] && candidates[i].front==z.front && candidates[i].extra==z.extra)return true;
        return false;
    };
    for(auto z:book.profile().items)if(!z.locked && !populated(z) && detected.items.size()<limit) {
        if(lookup(detected,z.id))z.id=nextId(detected);
        detected.items.push_back(std::move(z));
    }
    if(!copyDesk(book,setup,freshDesk(book,L"Mesa reconhecida")))return {};
    book.profile()=std::move(detected);book.resume=true;setup=std::move(proposed);
    return report;
}
} // namespace smb::zones
