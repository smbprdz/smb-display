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
    if(desktopOverlay(cls,{}))return false;
    MONITORINFO m{};m.cbSize=sizeof(m);RECT r{};
    if(!GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&m) || !GetWindowRect(w,&r))
        return true;
    return coversDesktop(r,m.rcMonitor,IsZoomed(w)!=FALSE,GetWindowLongPtrW(w,GWL_STYLE));
}
}
// A transparent flyout or clipping layer can span an entire monitor.
bool desktopOverlay(std::wstring_view cls,std::wstring_view image) noexcept {
    for(auto name:{L"#32768",L"WorkerW",L"Progman",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",
                   L"NotifyIconOverflowWindow",L"Xaml_WindowedPopupClass",
                   L"TopLevelWindowForOverflowXamlIsland",L"ScreenClippingHost",L"SIMBA.SMBDisplay.PhotoPicker"})
        if(cls==name)return true;
    if(image.empty())return false;
    for(auto name:{L"SnippingTool.exe",L"ScreenClippingHost.exe",L"ScreenSketch.exe",
                   L"ShellExperienceHost.exe",L"ShellHost.exe",L"StartMenuExperienceHost.exe"})
        if(CompareStringOrdinal(image.data(),int(image.size()),name,-1,TRUE)==CSTR_EQUAL)return true;
    return false;
}
bool coversDesktop(RECT r,RECT a,bool maximized,LONG_PTR style) noexcept {
    if(r.left>a.left || r.top>a.top || r.right<a.right || r.bottom<a.bottom)return false;
    // A normal maximized window may extend beyond the monitor on a display
    // without a taskbar. Keep borderless exclusive windows protected.
    const auto frame=WS_CAPTION|WS_THICKFRAME;
    return !(maximized && (style&frame)==frame && !(style&WS_POPUP));
}
Point EdgeIntent::observe(Rect front,Point p,Point raw,DWORD time,DWORD lastX,DWORD lastY,bool bottom) noexcept {
    Edge edge=Edge::None;
    if(front.has(p)) {
        if(p.x==front.l && raw.x<0) edge=Edge::Left;
        else if(p.x==front.r-1 && raw.x>0) edge=Edge::Right;
        if(p.y==front.t && raw.y<0 && (edge==Edge::None || -raw.y>=std::abs(raw.x))) edge=Edge::Top;
        if(bottom && p.y==front.b-1 && raw.y>0 && (edge==Edge::None || raw.y>=std::abs(raw.x))) edge=Edge::Bottom;
    }
    // A delivered vertical delta must not hide a clipped horizontal one.
    DWORD age=time-(side(edge)?lastX:lastY);
    // Do not consume a packet which has already moved the desktop on this
    // axis. A fresh nudge after resting on an edge must work in one packet.
    const bool repeated=edge==previous_ && time-last_<100;
    const bool nudge=age>=8 && (!last_ || time-last_>=8);
    const bool sustained=edge!=Edge::None && age>0 && age<0x80000000u && (repeated || nudge);
    last_=time;previous_=edge;
    if(!sustained) return {};
    auto limited=[](double v) {return std::clamp(v,-128.,128.);};
    return side(edge)?Point{limited(raw.x),0}:Point{0,limited(raw.y)};
}
void DropCapture::listen() noexcept {
    AcquireSRWLockExclusive(&lock_);
    sample_.reset();watching_=true;
    ReleaseSRWLockExclusive(&lock_);
}
void DropCapture::record(DropSample sample) noexcept {
    if(!watching() || !TryAcquireSRWLockExclusive(&lock_))return;
    if(watching_.exchange(false))sample_=sample;
    ReleaseSRWLockExclusive(&lock_);
}
std::optional<DropSample> DropCapture::finish(DWORD now) noexcept {
    AcquireSRWLockExclusive(&lock_);
    watching_=false;
    auto sample=sample_;sample_.reset();
    ReleaseSRWLockExclusive(&lock_);
    if(sample && now-sample->time<=650)return sample;
    return {};
}

double Stats::meanUs() const noexcept {return moves?ticksUs(totalTicks)/double(moves):0;}
double Stats::peakUs() const noexcept {return ticksUs(maxTicks);}
Stats Input::stats() const noexcept {
    return {moves_.load(),crossings_.load(),fallbacks_.load(),stops_.load(),peak_.load(),total_.load(),
            focusChanges_.load(),edgeSamples_.load(),dragClips_.load(),terminalCrossings_.load()};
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
    if(issue(s,screens)!=Issue::Ok || !sameWorkspace(screens,discover()) || !knownExtras(s,screens))return false;
    config_=s; screens_=screens;geometry_=compile(s,screens);
    ready_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!ready_) return false;
    // MSG.time and MSLLHOOKSTRUCT.time are 32-bit ticks. Compare them modulo 2^32.
    lastX_=lastY_=DWORD(GetTickCount64())-500;
    motion_.reset();intent_.reset();have_=warping_=pending_=false;
    checked_=nullptr;closing_=false;mismatches_=0;
    moves_=0;crossings_=0;fallbacks_=0;stops_=0;peak_=0;total_=0;
    focusChanges_=0;edgeSamples_=0;dragClips_=0;terminalCrossings_=0;terminalFocus_=overlayFocus_=false;
    desktop_=bounds();
    if(!safety_.arm(permit,trial)) {end();return false;}
    try { worker_=std::thread([this]{run();}); }
    catch(...) {safety_.stop(Reason::Fault);end();return false;}
    if(WaitForSingleObject(ready_,4000)!=WAIT_OBJECT_0 || !installed() || !safety_.active()) {
        fail(Reason::Fault);end();return false;
    }
    return true;
}
namespace {
bool imageName(HWND hwnd,wchar_t (&path)[2048],const wchar_t*& name) noexcept {
    DWORD pid{};GetWindowThreadProcessId(hwnd,&pid);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    DWORD n=DWORD(std::size(path));
    bool ok=process && QueryFullProcessImageNameW(process,0,path,&n);
    if(process)CloseHandle(process);
    if(!ok)return false;
    auto slash=std::wcsrchr(path,L'\\');name=slash?slash+1:path;return true;
}
}
bool Input::contextAvailable(bool pauseFullScreen) noexcept {
    auto focus=GetForegroundWindow();RECT current{},screen=bounds();
    if(!focus || !GetClipCursor(&current) || !EqualRect(&current,&screen))return false;
    if(!pauseFullScreen || !covers(focus))return true;
    wchar_t path[2048]{};const wchar_t* name=L"";
    return imageName(focus,path,name) && desktopOverlay({},name);
}
void Input::checkContext(bool fast) {
    if(!fast)pending_=false;
    auto hwnd=GetForegroundWindow();
    if(!hwnd) {checked_=nullptr;terminalFocus_=overlayFocus_=false;return;}
    DWORD pid{};GetWindowThreadProcessId(hwnd,&pid);
    wchar_t cls[96]{};GetClassNameW(hwnd,cls,int(std::size(cls)));
    const bool full=pid!=GetCurrentProcessId() && covers(hwnd);
    bool overlay=desktopOverlay(cls,{});
    if((full && (config_.prefs.pauseFullScreen || !fast)) || !config_.prefs.pauseApps.empty()) {
        if(fast) {
            // Only inspect an executable outside the mouse callback.
            if(!pending_) {
                pending_=PostThreadMessageW(tid_,wmCheck,0,0)!=0;
                if(!pending_){fail(Reason::Fault);return;}
            }
            if(!config_.prefs.pauseApps.empty() || (full && config_.prefs.pauseFullScreen))return;
        } else {
            wchar_t path[2048]{};const wchar_t* name=L"";
            bool ok=imageName(hwnd,path,name);
            if(!ok && !config_.prefs.pauseApps.empty()){fail(Reason::Desktop);return;}
            for(const auto& app:config_.prefs.pauseApps)
                if(!_wcsicmp(name,app.c_str())){fail(Reason::Excluded);return;}
            overlay=overlay || (ok && desktopOverlay({},name));
            if(config_.prefs.pauseFullScreen && full && !overlay){fail(Reason::Exclusive);return;}
        }
    }
    terminalFocus_=!wcscmp(cls,L"CASCADIA_HOSTING_WINDOW_CLASS") || !wcscmp(cls,L"ConsoleWindowClass");
    overlayFocus_=overlay;checkTime_=GetTickCount64();checked_=hwnd;
}
bool Input::eligible(POINT& p) noexcept {
    if(!safety_.active() || closing_ || warping_)return false;
    auto hwnd=GetForegroundWindow();
    if(hwnd!=checked_) {
        ++focusChanges_;
        // A menu can briefly remove the foreground HWND between two packets.
        // The physical trajectory does not change when keyboard focus does.
        if(hwnd)checkContext(true);
        else {checked_=nullptr;terminalFocus_=overlayFocus_=false;}
        if(!safety_.active())return false;
    }
    if(!hwnd && !config_.prefs.pauseApps.empty())return false;
    if((checked_!=hwnd || GetTickCount64()-checkTime_>250) && !pending_) {
        pending_=PostThreadMessageW(tid_,wmCheck,0,0)!=0;
        if(!pending_) {fail(Reason::Fault);return false;}
    }
    if(checked_!=hwnd)return false;
    RECT clip{};
    if(!GetCursorPos(&p) || !GetClipCursor(&clip)) {fail(Reason::Desktop);return false;}
    if(!EqualRect(&clip,&desktop_)) {
        // Respect native confinement without leaving the whole session off
        // when a menu or a screenshot drag briefly owns the cursor.
        have_=false;motion_.reset();intent_.reset();
        GUITHREADINFO gui{};gui.cbSize=sizeof(gui);
        if(overlayFocus_ || (GetGUIThreadInfo(0,&gui) &&
           (gui.flags&(GUI_INMOVESIZE|GUI_INMENUMODE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE)))) {
            ++dragClips_;return false;
        }
        fail(Reason::Exclusive);return false;
    }
    CURSORINFO ci{};ci.cbSize=sizeof(ci);
    if(!GetCursorInfo(&ci) || (!(ci.flags&CURSOR_SHOWING) && !overlayFocus_)) {have_=false;return false;}
    return true;
}
bool Input::apply(POINT origin,Point d,bool fallback) noexcept {
    if(!have_ || !same(expected_,origin)) {
        precise_=centre(origin);motion_.reset();
    }
    const auto candidate=precise_+d;
    auto& g=geometry_;
    const bool managed=g.front.has(precise_) || g.rear.has(precise_) || g.guestAt(precise_);
    // Attached monitors never inherit a second exit through their native seam.
    // Explicitly native displays retain Windows behaviour outside hidden areas.
    if(!managed && !g.hidden(candidate)){have_=false;return false;}
    if(managed && !g.front.has(candidate) && !g.rear.has(candidate) && !g.guestAt(candidate)) {
        for(const auto& screen:screens_)if(screen.area.has(candidate)) {
            have_=false;return false;
        }
    }
    Result result=managed?advance(g,motion_,precise_,d):Result{escape(g,candidate),Edge::None,0,true,true};
    if(!g.visible(result.position)) {fail(Reason::Fault);return false;}
    precise_=result.position;expected_=pixel(precise_);have_=true;
    if(!result.adjusted && !fallback) return false;
    if(result.stopped) ++stops_;
    if(result.crossings)intent_.reset();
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
    if(result.crossings) {
        crossings_+=result.crossings;
        if(terminalFocus_)terminalCrossings_+=result.crossings;
    }
    return true;
}

LRESULT CALLBACK Input::hook(int code,WPARAM type,LPARAM data) noexcept {
    Input* w=current_;
    auto next=[&]() {return CallNextHookEx(nullptr,code,type,data);};
    if(!w || code!=HC_ACTION || !data || w->warping_ || !w->safety_.active())
        return next();
    const auto& m=*reinterpret_cast<MSLLHOOKSTRUCT*>(data);
    if(m.flags&(LLMHF_INJECTED|LLMHF_LOWER_IL_INJECTED)) return next();
    if(type!=WM_MOUSEMOVE) {
        if((type==WM_LBUTTONUP || type==WM_RBUTTONUP) && w->release.watching() &&
           type==WPARAM(GetSystemMetrics(SM_SWAPBUTTON)?WM_RBUTTONUP:WM_LBUTTONUP)) {
            const auto held=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
            unsigned mods=(held(VK_SHIFT)?MOD_SHIFT:0u)|(held(VK_CONTROL)?MOD_CONTROL:0u)|
                          (held(VK_MENU)?MOD_ALT:0u);
            w->release.record({centre(m.pt),m.time,mods,held(VK_ESCAPE)});
        }
        return next();
    }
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
    auto& g=geometry_;
    const auto* guest=g.guestAt(candidate);
    const bool front=g.front.has(candidate);
    if(!front && !guest && (!g.rear.has(candidate) || g.seams.empty())){intent_.reset();return;}
    auto host=front?g.front:guest?guest->guest:g.rear;
    auto connected=[&](Edge e) {
        if(guest)return e==opposite(guest->edge);
        for(const auto& link:g.seams)if(link.host==host && link.edge==e)return true;
        return front && e!=Edge::Bottom;
    };
    auto time=DWORD(GetMessageTime());
    if(DWORD(GetTickCount64())-time>100) {intent_.reset();return;}
    if(candidate.x==host.l || candidate.x==host.r-1 || candidate.y==host.t || candidate.y==host.b-1)++edgeSamples_;
    auto delta=intent_.observe(host,candidate,
        {double(mouse.lLastX),double(mouse.lLastY)},time,lastX_,lastY_,connected(Edge::Bottom));
    if(!delta.x && !delta.y) return;
    if(!connected(delta.x<0?Edge::Left:delta.x>0?Edge::Right:delta.y<0?Edge::Top:Edge::Bottom))return;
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
