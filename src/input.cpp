#include "input.hpp"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <stdexcept>

namespace smb {
thread_local Input* Input::current_=nullptr;
namespace {
constexpr UINT wmCheck=WM_APP+60;
constexpr wchar_t sinkClass[]=L"SIMBA.SMBDisplay.Raw.V1";
Point centre(POINT p) noexcept { return {p.x+.5,p.y+.5}; }
POINT pixel(Point p) noexcept { return {LONG(std::floor(p.x)),LONG(std::floor(p.y))}; }
bool same(POINT a,POINT b) noexcept { return a.x==b.x && a.y==b.y; }
RECT bounds() noexcept {
    auto x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x,y,x+GetSystemMetrics(SM_CXVIRTUALSCREEN),y+GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}
double ticksUs(unsigned long long ticks) noexcept {
    LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
    return f.QuadPart?double(ticks)*1000000./double(f.QuadPart):0.;
}
bool covers(HWND w) noexcept {
    if(!w || w==GetShellWindow() || IsIconic(w)) return false;
    wchar_t cls[80]{};GetClassNameW(w,cls,80);
    if(!wcscmp(cls,L"WorkerW") || !wcscmp(cls,L"Progman") || !wcscmp(cls,L"Shell_TrayWnd")) return false;
    MONITORINFO m{};m.cbSize=sizeof(m);RECT r{};
    if(!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&m) || !GetWindowRect(w,&r))
        return true;
    auto& a=m.rcMonitor;
    return r.left<=a.left && r.top<=a.top && r.right>=a.right && r.bottom>=a.bottom;
}
}
Point EdgeIntent::observe(Rect front,Point p,Point raw,DWORD time,DWORD lastX,DWORD lastY) noexcept {
    Edge edge=Edge::None;
    if(front.has(p)) {
        if(p.x==front.l && raw.x<0) edge=Edge::Left;
        else if(p.x==front.r-1 && raw.x>0) edge=Edge::Right;
        if(p.y==front.t && raw.y<0 && (edge==Edge::None || -raw.y>=std::abs(raw.x))) edge=Edge::Top;
    }
    // A delivered vertical delta must not hide a clipped horizontal one.
    DWORD age=time-(side(edge)?lastX:lastY);
    bool sustained=edge!=Edge::None && edge==previous_ && time-last_<100 && age>1 && age<0x80000000u;
    last_=time;previous_=edge;
    if(!sustained) return {};
    auto limited=[](double v) {return std::clamp(v,-128.,128.);};
    return side(edge)?Point{limited(raw.x),0}:Point{0,limited(raw.y)};
}
double Stats::meanUs() const noexcept {return moves?ticksUs(totalTicks)/double(moves):0;}
double Stats::peakUs() const noexcept {return ticksUs(maxTicks);}
Stats Input::stats() const noexcept {
    return {moves_.load(),crossings_.load(),fallbacks_.load(),stops_.load(),peak_.load(),total_.load()};
}
Input::~Input(){end();}
void Input::end() noexcept {
    closing_=true;
    if(worker_.joinable()) {
        if(DWORD id=tid_.load()) PostThreadMessageW(id,WM_QUIT,0,0);
        worker_.join();
    }
    if(ready_) CloseHandle(ready_);
    ready_=nullptr;installed_=false;tid_=0;
}
void Input::fail(Reason why) noexcept {
    if (safety_.active()) safety_.stop(why);
    if(auto id=tid_.load()) PostThreadMessageW(id,WM_QUIT,0,0);
}
bool Input::begin(const Settings& s,const Screens& screens,unsigned permit,bool trial) {
    if(!safety_.ready() || !safety_.editorKey() || safety_.active()) return false;
    end();
    if(issue(s,screens)!=Issue::Ok || !matches(s,discover())) return false;
    config_=s; screens_=screens;geometry_=compile(s,screens);
    ready_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!ready_) return false;
    // MSG.time and MSLLHOOKSTRUCT.time are 32-bit ticks. Compare them modulo 2^32.
    lastX_=lastY_=DWORD(GetTickCount64())-500;
    motion_.reset();intent_.reset();have_=warping_=pending_=false;
    checked_=nullptr;closing_=false;mismatches_=0;
    moves_=0;crossings_=0;fallbacks_=0;stops_=0;peak_=0;total_=0;
    desktop_=bounds();
    if(!safety_.arm(permit,trial)) {end();return false;}
    try { worker_=std::thread([this]{run();}); }
    catch(...) {safety_.stop(Reason::Fault);end();return false;}
    if(WaitForSingleObject(ready_,4000)!=WAIT_OBJECT_0 || !installed() || !safety_.active()) {
        fail(Reason::Fault);end();return false;
    }
    return true;
}
bool Input::contextAvailable() noexcept {
    auto focus=GetForegroundWindow();
    RECT current{},screen=bounds();
    return focus && !covers(focus) && GetClipCursor(&current) && EqualRect(&current,&screen);
}
void Input::checkContext() {
    pending_=false;
    auto hwnd=GetForegroundWindow();
    if(!hwnd) {checked_=nullptr;return;}
    DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
    if(config_.prefs.pauseFullScreen && pid!=GetCurrentProcessId() && covers(hwnd)) {
        fail(Reason::Exclusive);return;
    }
    if(!config_.prefs.pauseApps.empty()) {
        HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        wchar_t path[2048]{};DWORD n=DWORD(std::size(path));
        bool ok=process && QueryFullProcessImageNameW(process,0,path,&n);
        if(process) CloseHandle(process);
        if(!ok) {fail(Reason::Desktop);return;}
        const auto* slash=std::wcsrchr(path,L'\\');
        for(auto& app:config_.prefs.pauseApps)
            if(!_wcsicmp(slash?slash+1:path,app.c_str())) {fail(Reason::Excluded);return;}
    }
    checkTime_=GetTickCount64();
    checked_=hwnd;
}
bool Input::eligible(POINT& p) noexcept {
    if(!safety_.active() || closing_ || warping_) return false;
    auto hwnd=GetForegroundWindow();
    bool changed=!hwnd || hwnd!=checked_;
    if((changed || GetTickCount64()-checkTime_>250) && !pending_) {
        pending_=PostThreadMessageW(tid_,wmCheck,0,0)!=0;
        if(!pending_) {fail(Reason::Fault);return false;}
    }
    if(changed) {have_=false;motion_.reset();intent_.reset();return false;}
    RECT clip{};
    if(!GetCursorPos(&p) || !GetClipCursor(&clip)) {fail(Reason::Desktop);return false;}
    if(!EqualRect(&clip,&desktop_)) {fail(Reason::Exclusive);return false;}
    CURSORINFO ci{};ci.cbSize=sizeof(ci);
    if(!GetCursorInfo(&ci) || !(ci.flags&CURSOR_SHOWING)) {have_=false;return false;}
    return true;
}
bool Input::apply(POINT origin,Point d,bool fallback) noexcept {
    if(!have_ || !same(expected_,origin)) {
        precise_=centre(origin);motion_.reset();
    }
    const auto candidate=precise_+d;
    auto& g=geometry_;
    bool inPair=g.front.has(precise_)||g.rear.has(precise_);
    if(!inPair || (!g.front.has(candidate) && !g.rear.has(candidate) && screens_.size()>2)) {
        // An unrelated screen stays native, except for a landing in an occlusion.
        bool third=false;
        for(auto& s:screens_) if (s.area.has(candidate) && s.area!=g.rear && s.area!=g.front) third=true;
        if((!inPair||third) && !g.hidden(candidate)) {have_=false;return false;}
    }
    Result result=inPair?advance(g,motion_,precise_,d):Result{escape(g,candidate),Edge::None,0,true,true};
    if(!g.visible(result.position)) {fail(Reason::Fault);return false;}
    precise_=result.position;expected_=pixel(precise_);have_=true;
    if(!result.adjusted && !fallback) return false;
    if(result.stopped) ++stops_;
    if(result.crossings) {crossings_+=result.crossings;intent_.reset();}
    if(fallback) ++fallbacks_;
    if(!safety_.active() || closing_) return false;
    if(!same(origin,expected_)) {
        auto area=bounds();
        if(!EqualRect(&area,&desktop_) || GetSystemMetrics(SM_CMONITORS)!=int(screens_.size())) {
            fail(Reason::Topology);return false;
        }
        warping_=true;
        bool ok=SetCursorPos(expected_.x,expected_.y)!=0;
        warping_=false;
        POINT actual{};
        if(!ok) {have_=false;fail(Reason::Fault);return false;}
        if(!GetCursorPos(&actual)) {have_=false;fail(Reason::Desktop);return false;}
        if(!same(actual,expected_)) {
            // A later hardware packet can win the race between set and read.
            // Never fight a clip or send a second warp from this callback.
            have_=false;motion_.reset();intent_.reset();
            RECT clip{};
            if(!GetClipCursor(&clip) || !EqualRect(&clip,&desktop_)) {fail(Reason::Exclusive);return false;}
            if(!g.visible(centre(actual)) || ++mismatches_>=3) {fail(Reason::Position);return false;}
            return true;
        }
        mismatches_=0;
    }
    return true;
}

LRESULT CALLBACK Input::hook(int code,WPARAM type,LPARAM data) noexcept {
    Input* w=current_;
    auto next=[&]() {return CallNextHookEx(nullptr,code,type,data);};
    if(!w || code!=HC_ACTION || type!=WM_MOUSEMOVE || !data || w->warping_ || !w->safety_.active())
        return next();
    const auto& m=*reinterpret_cast<MSLLHOOKSTRUCT*>(data);
    if(m.flags&(LLMHF_INJECTED|LLMHF_LOWER_IL_INJECTED)) return next();
    LARGE_INTEGER start{},end{};QueryPerformanceCounter(&start);
    POINT origin{};
    if(!w->eligible(origin)) return next();
    Point d{double(m.pt.x)-origin.x,double(m.pt.y)-origin.y};
    if(!d.x && !d.y && !w->geometry_.hidden(centre(origin))) return next();
    if(d.x) w->lastX_=m.time;
    if(d.y) w->lastY_=m.time;
    bool handled=w->apply(origin,d,false);
    QueryPerformanceCounter(&end);
    auto ticks=static_cast<unsigned long long>(end.QuadPart-start.QuadPart);
    ++w->moves_;w->total_+=ticks;
    if(ticks>w->peak_.load()) w->peak_=ticks;
    if(handled && w->safety_.active()) return 1;
    return next();
}
void Input::raw(HRAWINPUT id) noexcept {
    if(!safety_.active() || closing_ || warping_) return;
    RAWINPUT event{};
    UINT bytes=sizeof(event);
    if(GetRawInputData(id,RID_INPUT,&event,&bytes,sizeof(RAWINPUTHEADER))==UINT(-1) ||
       event.header.dwType!=RIM_TYPEMOUSE || !event.header.hDevice) return;
    auto& mouse=event.data.mouse;
    if((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) || (!mouse.lLastX && !mouse.lLastY)) return;
    POINT p{};
    if(!GetCursorPos(&p)) {fail(Reason::Desktop);return;}
    Point candidate{double(p.x),double(p.y)};
    if(!geometry_.front.has(candidate)) {intent_.reset();return;}
    auto time=DWORD(GetMessageTime());
    if(DWORD(GetTickCount64())-time>100) {intent_.reset();return;}
    auto delta=intent_.observe(geometry_.front,candidate,
        {double(mouse.lLastX),double(mouse.lLastY)},time,lastX_,lastY_);
    if(!delta.x && !delta.y) return;
    POINT after{};
    if(eligible(after) && same(p,after)) apply(p,delta,true);
}
LRESULT CALLBACK Input::sink(HWND hwnd,UINT msg,WPARAM w,LPARAM l) noexcept {
    if(current_ && msg==WM_INPUT) current_->raw(reinterpret_cast<HRAWINPUT>(l));
    return DefWindowProcW(hwnd,msg,w,l);
}
void Input::serve() {
    current_=this;
    MSG msg{};PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
    tid_=GetCurrentThreadId();
    checkContext();
    if(closing_ || !safety_.active() || !safety_.ready() || !safety_.editorKey()) return;
    RECT initialClip{};
    if(!GetClipCursor(&initialClip) || !EqualRect(&initialClip,&desktop_)) {
        fail(Reason::Exclusive);return;
    }
    if(config_.prefs.rawEdges) {
        WNDCLASSW c{};
        c.lpfnWndProc=sink;c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=sinkClass;
        if(!RegisterClassW(&c) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) {
            fail(Reason::Fault);return;
        }
        rawWindow_=CreateWindowExW(0,sinkClass,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,c.hInstance,nullptr);
        RAWINPUTDEVICE device{1,2,RIDEV_INPUTSINK,rawWindow_};
        if(!rawWindow_ || !RegisterRawInputDevices(&device,1,sizeof(device))) {
            fail(Reason::Fault);return;
        }
    }
    if(!safety_.active() || closing_) return;
    // Only Safety::arm can set the live latch. Diagnostic and test paths cannot authorize it.
    hook_=SetWindowsHookExW(WH_MOUSE_LL,hook,GetModuleHandleW(nullptr),0);
    if(!hook_) {fail(Reason::Fault);return;}
    installed_=true;SetEvent(ready_);
    // If activation occurs with the cursor already covered, prefer a visible point.
    POINT p{};
    if (eligible(p) && geometry_.hidden(centre(p))) apply(p,{},false);
    while(!closing_ && safety_.active()) {
        int result=GetMessageW(&msg,nullptr,0,0);
        if(result<=0) break;
        if(msg.message==wmCheck && !msg.hwnd) checkContext();
        else DispatchMessageW(&msg);
    }
}
void Input::run() noexcept {
    try {serve();} catch(...) {fail(Reason::Fault);}
    installed_=false;
    if(hook_) {UnhookWindowsHookEx(hook_);hook_=nullptr;}
    if(current_ && config_.prefs.rawEdges) {
        if(rawWindow_) {
            RAWINPUTDEVICE remove{1,2,RIDEV_REMOVE,nullptr};
            RegisterRawInputDevices(&remove,1,sizeof(remove));
            DestroyWindow(rawWindow_);rawWindow_=nullptr;
        }
        UnregisterClassW(sinkClass,GetModuleHandleW(nullptr));
    }
    current_=nullptr;
    if(!closing_ && safety_.active()) safety_.stop(Reason::Fault);
    tid_=0;
    SetEvent(ready_);
}
} // namespace smb
