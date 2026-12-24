#include "snap.hpp"
#include <windowsx.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace smb::zones {
namespace {
constexpr wchar_t previewClass[]=L"SIMBA.SMBDisplay.DropPreview";
constexpr auto eventFlags=WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS;
Rect fromRect(RECT r) noexcept {return {double(r.left),double(r.top),double(r.right),double(r.bottom)};}
bool withinTolerance(double a,double b,double tolerance=2) noexcept {return std::abs(a-b)<=tolerance;}
bool sameSize(Rect a,Rect b) noexcept {return withinTolerance(a.width(),b.width()) && withinTolerance(a.height(),b.height());}
bool samePosition(Rect a,Rect b,double tolerance=3) noexcept {
    return withinTolerance(a.l,b.l,tolerance) && withinTolerance(a.t,b.t,tolerance) &&
           withinTolerance(a.r,b.r,tolerance) && withinTolerance(a.b,b.b,tolerance);
}
bool held(int key) noexcept {return (GetAsyncKeyState(key)&0x8000)!=0;}
bool movingButton() noexcept {return held(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON);}
std::optional<Point> cursor() noexcept {
    POINT p{};if(!GetCursorPos(&p))return {};
    return Point{p.x+.5,p.y+.5};
}
std::wstring processName(const WindowRef& ref) {
    if(!ref.current())return {};
    HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,ref.process);
    if(!proc)return {};
    wchar_t path[4096]{};DWORD n=DWORD(std::size(path));
    bool ok=QueryFullProcessImageNameW(proc,0,path,&n)!=0;CloseHandle(proc);
    if(!ok)return {};
    const auto* slash=wcsrchr(path,L'\\');
    return slash?slash+1:path;
}
struct ScopedHandle {
    HANDLE handle{};
    ScopedHandle()=default;
    ScopedHandle(const ScopedHandle&)=delete;
    ScopedHandle& operator=(const ScopedHandle&)=delete;
    ~ScopedHandle(){if(handle)CloseHandle(handle);}
};
struct UserData {
    alignas(TOKEN_USER) BYTE bytes[TOKEN_USER_MAX_SIZE]{};
    PSID load(HANDLE token) noexcept {
        DWORD n{};
        if(!GetTokenInformation(token,TokenUser,bytes,sizeof(bytes),&n))return nullptr;
        return reinterpret_cast<TOKEN_USER*>(bytes)->User.Sid;
    }
};
DWORD integrity(HANDLE token) noexcept {
    alignas(TOKEN_MANDATORY_LABEL) BYTE buf[TOKEN_INTEGRITY_LEVEL_MAX_SIZE]{};
    DWORD n{};
    if(!GetTokenInformation(token,TokenIntegrityLevel,buf,sizeof(buf),&n))return 0;
    auto sid=reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buf)->Label.Sid;
    if(!sid || !IsValidSid(sid))return 0;
    const auto count=*GetSidSubAuthorityCount(sid);
    return count?*GetSidSubAuthority(sid,count-1):0;
}
bool terminalProcess(HANDLE proc,const wchar_t* cls) noexcept {
    wchar_t path[2048]{};
    DWORD n=DWORD(std::size(path));
    if(!QueryFullProcessImageNameW(proc,0,path,&n))return false;
    auto slash=std::wcsrchr(path,L'\\');
    return slash && terminalIdentity(cls,slash+1);
}
bool allowedProcess(WindowRef& ref,const wchar_t* cls) noexcept {
    ScopedHandle proc,target;
    proc.handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,ref.process);
    if(!proc.handle || !OpenProcessToken(proc.handle,TOKEN_QUERY,&target.handle))return false;
    TOKEN_ELEVATION elevation{};DWORD n{};
    if(!GetTokenInformation(target.handle,TokenElevation,&elevation,sizeof(elevation),&n))return false;
    ref.terminal=terminalProcess(proc.handle,cls);
    ref.elevated=elevation.TokenIsElevated!=0;
    // Ordinary application windows retain the existing policy. Never request
    // elevation or relax UIPI. Only same-session peers can be terminal targets.
    if(!ref.elevated && !ref.terminal)return true;
    if(!ref.terminal)return false;
    ScopedHandle self;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&self.handle))return false;
    TOKEN_ELEVATION ours{};
    if(!GetTokenInformation(self.handle,TokenElevation,&ours,sizeof(ours),&n))return false;
    DWORD ownSession{},otherSession{};
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&ownSession) ||
       !ProcessIdToSessionId(ref.process,&otherSession))return false;
    UserData first,second;
    auto a=first.load(self.handle),b=second.load(target.handle);
    if(!a || !b || !IsValidSid(a) || !IsValidSid(b))return false;
    return terminalPeer(ours.TokenIsElevated!=0,ref.elevated,integrity(self.handle),integrity(target.handle),
                        EqualSid(a,b)!=FALSE,ownSession==otherSession);
}
bool hitBorder(HWND w,Point pt) noexcept {
    if(pt.x<SHRT_MIN || pt.x>SHRT_MAX || pt.y<SHRT_MIN || pt.y>SHRT_MAX)return false;
    DWORD_PTR response{};
    if(!SendMessageTimeoutW(w,WM_NCHITTEST,0,MAKELPARAM(int(std::floor(pt.x)),int(std::floor(pt.y))),
                            SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,35,&response))return false;
    return isBorder(int(response));
}
Rect originalSize(HWND w,Rect fallback) noexcept {
    if(!IsZoomed(w))return fallback;
    WINDOWPLACEMENT placement{};placement.length=sizeof(placement);
    MONITORINFO m{};m.cbSize=sizeof(m);
    if(!GetWindowPlacement(w,&placement) ||
       !GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&m))return fallback;
    auto r=fromRect(placement.rcNormalPosition);
    return offset(r,{double(m.rcWork.left-m.rcMonitor.left),double(m.rcWork.top-m.rcMonitor.top)});
}
COLORREF native(unsigned rgb) noexcept {return RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255);}
}
bool terminalIdentity(std::wstring_view cls,std::wstring_view exe) noexcept {
    auto name=[&](std::wstring_view expected) {
        return exe.size()==expected.size() &&
            CompareStringOrdinal(exe.data(),int(exe.size()),expected.data(),int(expected.size()),TRUE)==CSTR_EQUAL;
    };
    if(cls==L"CASCADIA_HOSTING_WINDOW_CLASS")return name(L"WindowsTerminal.exe") || name(L"WindowsTerminalPreview.exe");
    if(cls==L"ConsoleWindowClass")return name(L"conhost.exe") || name(L"OpenConsole.exe");
    if(cls==L"mintty")return name(L"mintty.exe");
    if(cls==L"Alacritty")return name(L"alacritty.exe");
    if(cls==L"org.wezfurlong.wezterm")return name(L"wezterm-gui.exe");
    return false;
}
bool terminalPeer(bool hostElevated,bool targetElevated,DWORD host,DWORD target,
                  bool sameUser,bool sameSession) noexcept {
    if(!sameUser || !sameSession || !host || !target || host>=SECURITY_MANDATORY_SYSTEM_RID ||
       target>=SECURITY_MANDATORY_SYSTEM_RID || target>host)return false;
    if(!targetElevated)return target<SECURITY_MANDATORY_HIGH_RID;
    return hostElevated && host==target && target==SECURITY_MANDATORY_HIGH_RID;
}
bool acceptsGrid(Rect actual,Rect desired,Rect area,const Surface& screen,UINT dpi) noexcept {
    if(!usable(actual) || !area.includes(actual) || !screen.clear(actual))return false;
    // Terminal may round the resize to the nearest character cell.
    // Never let this tolerance push an edge outside the zone or into a hole.
    auto scale=std::clamp(double(dpi)/96.,1.,3.);
    return withinTolerance(actual.l,desired.l,3.) && withinTolerance(actual.t,desired.t,3.) &&
           withinTolerance(actual.width(),desired.width(),12.*scale) &&
           withinTolerance(actual.height(),desired.height(),24.*scale);
}
Rect shrinkGridRequest(Rect desired,Rect actual,Rect area,UINT dpi) noexcept {
    auto scale=std::clamp(double(dpi)/96.,1.,3.);
    if(!usable(actual) || !usable(desired) || !area.includes(desired) ||
       !withinTolerance(actual.l,desired.l,3.) || !withinTolerance(actual.t,desired.t,3.))return desired;
    auto dx=actual.width()-desired.width(),dy=actual.height()-desired.height();
    // Bias the second request toward the previous cell only on an overflowing
    // axis. Verify the resulting visible frame again before accepting it.
    if(actual.r>area.r && dx>0 && dx<=12.*scale)desired.r-=std::ceil(dx)+1.;
    if(actual.b>area.b && dy>0 && dy<=24.*scale)desired.b-=std::ceil(dy)+1.;
    return desired;
}
const wchar_t* feedback(Feedback state) {
    switch(state) {
    case Feedback::Invalid:return L"Zona indisponível. Abra Editar mesa e revise os limites.";
    case Feedback::TerminalAccess:return L"Terminal como administrador. Na bandeja, escolha Reabrir como administrador.";
    case Feedback::Restricted:return L"A janela não aceita encaixe ou exige mais permissões.";
    case Feedback::TooSmall:return L"O aplicativo exige uma janela maior. Amplie a zona ou reduza as margens.";
    case Feedback::Rejected:return L"A janela não aceitou os limites da zona. O encaixe foi cancelado.";
    case Feedback::CannotSave:return L"Não foi possível salvar as posições neste diretório.";
    case Feedback::Conflicts:return L"Há zonas em conflito. Corrija as áreas sinalizadas no editor.";
    case Feedback::NoHotkey:return L"Atalho de zona ocupado. Confira Perfis ou use o menu da bandeja.";
    case Feedback::NoHook:return L"O Windows não disponibilizou os eventos de arrasto. O cursor continua independente.";
    case Feedback::NoPrevious:return L"Esta janela ainda não foi encaixada pelo SMB Display.";
    default:return L"";
    }
}
Drop decideDrop(const DragGesture& drag,bool enabled,bool down,bool modifierHeld,bool known,bool target,bool moved) {
    if(!enabled || !drag.eligible || drag.cancelled || down || !moved)return Drop::Ignore;
    if(modifierHeld && target)return Drop::Snap;
    return known?Drop::Restore:Drop::Ignore;
}
bool dropModifier(Modifier key,const std::optional<DropSample>& sample,bool live) noexcept {
    if(!sample)return live;
    if(sample->cancelled)return false;
    switch(key) {
    case Modifier::Shift:return (sample->modifiers&MOD_SHIFT)!=0;
    case Modifier::Ctrl:return (sample->modifiers&MOD_CONTROL)!=0;
    case Modifier::Alt:return (sample->modifiers&MOD_ALT)!=0;
    case Modifier::None:return true;
    default:return false;
    }
}
bool modifierDown(Modifier key) {
    switch(key) {
    case Modifier::Shift:return held(VK_SHIFT);
    case Modifier::Ctrl:return held(VK_CONTROL);
    case Modifier::Alt:return held(VK_MENU);
    case Modifier::None:return true;
    default:return false;
    }
}
bool isBorder(int hit) noexcept {return hit>=HTLEFT && hit<=HTBOTTOMRIGHT;}
bool WindowRef::current() const noexcept {
    DWORD id{};
    return window && IsWindow(window) && GetWindowThreadProcessId(window,&id)==thread && id==process;
}
std::optional<WindowRef> compatible(HWND w,bool ownTest) noexcept {
    if(!w || !IsWindow(w) || w==GetDesktopWindow() || w==GetShellWindow() ||
       GetAncestor(w,GA_ROOT)!=w || !IsWindowEnabled(w) || IsIconic(w)) return {};
    DWORD pid{};auto thread=GetWindowThreadProcessId(w,&pid);
    if(!thread || !pid)return {};
    if(ownTest) {
        if(pid!=GetCurrentProcessId())return {};
    } else if(pid==GetCurrentProcessId() || !IsWindowVisible(w) || IsHungAppWindow(w))return {};
    auto flags=GetWindowLongPtrW(w,GWL_STYLE),ex=GetWindowLongPtrW(w,GWL_EXSTYLE);
    if((flags&WS_CHILD) || !(flags&WS_THICKFRAME) || (ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) ||
       GetWindow(w,GW_OWNER))return {};
    wchar_t cls[128]{};GetClassNameW(w,cls,int(std::size(cls)));
    for(auto bad:{L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",L"#32770",L"Windows.UI.Core.CoreWindow"})
        if(!wcscmp(cls,bad))return {};
    WindowRef ref{w,pid,thread};
    if(!ownTest) {
        DWORD cloaked=0;
        if(SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) && cloaked)return {};
        if(!allowedProcess(ref,cls))return {};
    }
    return ref;
}
std::optional<Frame> frameOf(HWND w) noexcept {
    RECT r{},v{};
    if(!GetWindowRect(w,&r) || r.right<=r.left || r.bottom<=r.top)return {};
    auto outer=fromRect(r);Frame f{outer,outer,{}};
    if(IsWindowVisible(w) && !IsZoomed(w) &&
        SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_EXTENDED_FRAME_BOUNDS,&v,sizeof(v)))) {
        auto visible=fromRect(v);
        Insets margins{visible.l-outer.l,visible.t-outer.t,outer.r-visible.r,outer.b-visible.b};
        if(outer.includes(visible) && usable(visible) && margins.left<64 && margins.right<64 &&
           margins.top<64 && margins.bottom<64)f={outer,visible,margins};
    }
    return f;
}
bool fits(HWND w,Rect target) noexcept {
    if(!usable(target) || target.width()>100000 || target.height()>100000)return false;
    MINMAXINFO dim{};
    dim.ptMinTrackSize={GetSystemMetrics(SM_CXMINTRACK),GetSystemMetrics(SM_CYMINTRACK)};
    dim.ptMaxTrackSize={100000,100000};
    DWORD_PTR result{};
    if(!SendMessageTimeoutW(w,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&dim),
                            SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,70,&result))return false;
    return target.width()>=dim.ptMinTrackSize.x && target.height()>=dim.ptMinTrackSize.y &&
          (dim.ptMaxTrackSize.x<=0 || target.width()<=dim.ptMaxTrackSize.x) &&
          (dim.ptMaxTrackSize.y<=0 || target.height()<=dim.ptMaxTrackSize.y);
}
bool put(const WindowRef& ref,Rect target,bool restoreZoom) noexcept {
    if(!ref.current() || !usable(target) || IsIconic(ref.window) ||
       std::abs(target.l)>100000 || std::abs(target.t)>100000 ||
       target.width()>100000 || target.height()>100000)return false;
    if(IsZoomed(ref.window)) {
        if(!restoreZoom)return false;
        ShowWindowAsync(ref.window,SW_SHOWNOACTIVATE);
    }
    auto flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER;
    if(ref.thread!=GetCurrentThreadId())flags|=SWP_ASYNCWINDOWPOS;
    return SetWindowPos(ref.window,nullptr,int(std::round(target.l)),int(std::round(target.t)),
                        int(std::round(target.width())),int(std::round(target.height())),UINT(flags))!=FALSE;
}
Rect restoreNear(Rect original,Point mouse,const Desk& d,Rect current) noexcept {
    const Surface* s=nullptr;
    for(auto& candidate:d.displays)if(candidate.display.has(mouse))s=&candidate;
    for(auto& pair:d.extras)if(pair.second.display.has(mouse))s=&pair.second;
    if(!s || s->covered(mouse) || !usable(original))return current;
    const double ratio=std::clamp((mouse.x-current.l)/std::max(1.,current.width()),0.,1.);
    Rect best{};double bestArea=0;
    auto prefer=[&](Rect r) {
        if(r.width()<minWidth || r.height()<minHeight || !r.has(mouse))return;
        double width=std::min(original.width(),r.width()),height=std::min(original.height(),r.height());
        double x=std::clamp(mouse.x-ratio*width,r.l,r.r-width);
        double y=std::clamp(mouse.y-22,r.t,r.b-height);
        Rect target=pixels({x,y,x+width,y+height});
        if(width*height>bestArea && s->clear(target)){bestArea=width*height;best=target;}
    };
    prefer(s->work);
    for(unsigned k=unsigned(Anchor::LeftOf);k<unsigned(Anchor::Count);++k)prefer(reference(*s,Anchor(k)));
    return bestArea?best:current;
}

LRESULT CALLBACK HintWindows::proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto item=reinterpret_cast<Item*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        item=static_cast<Item*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(item));
    }
    if(msg==WM_NCHITTEST)return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT && item) {
        PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);if(!dc)return 0;
        RECT r{};GetClientRect(w,&r);
        HBRUSH color=CreateSolidBrush(native(item->tooSmall?0xd64b55:item->color));
        FillRect(dc,&r,color);
        HBRUSH rim=static_cast<HBRUSH>(GetStockObject(item->bright?WHITE_BRUSH:BLACK_BRUSH));
        int depth=item->bright?5:2;
        for(int i=0;i<depth;++i) {FrameRect(dc,&r,rim);InflateRect(&r,-1,-1);}
        int midX=(r.left+r.right)/2,midY=(r.top+r.bottom)/2;
        int half=std::min(200,std::max(1,midX-12));
        RECT labelBox{midX-half,midY-26,midX+half,midY+26};
        HBRUSH dark=CreateSolidBrush(RGB(16,18,22));
        auto old=SelectObject(dc,dark);
        RoundRect(dc,labelBox.left,labelBox.top,labelBox.right,labelBox.bottom,16,16);
        SelectObject(dc,old);DeleteObject(dark);DeleteObject(color);
        auto font=CreateFontW(-20,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto previous=SelectObject(dc,font);
        SetTextColor(dc,RGB(255,255,255));SetBkMode(dc,TRANSPARENT);
        InflateRect(&labelBox,-6,0);
        DrawTextW(dc,item->tooSmall?L"Janela maior que a zona":item->text.c_str(),-1,&labelBox,
                  DT_NOPREFIX|DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        SelectObject(dc,previous);DeleteObject(font);EndPaint(w,&ps);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
void HintWindows::clear() noexcept {
    for(auto& i:items_) if(i->hwnd)DestroyWindow(i->hwnd);
    items_.clear();selected_=0;tooSmall_=false;
}
void HintWindows::show(const Desk& desk,const Profile& p,unsigned choice,bool visible,bool tooSmall) {
    bool first=items_.empty();
    if(!first && selected_==choice && tooSmall_==tooSmall)return;
    if(first) {
        WNDCLASSW c{};c.hInstance=GetModuleHandleW(nullptr);c.lpfnWndProc=proc;c.lpszClassName=previewClass;
        if(!RegisterClassW(&c) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Drop class");
        for(size_t i=0;i<p.items.size();++i) {
            auto& z=p.items[i];auto target=resolve(z,p,desk);
            if(!target.valid())continue;
            auto hint=std::make_unique<Item>();
            hint->id=z.id;hint->text=std::to_wstring(i+1)+L"    "+z.name;hint->color=z.color;
            auto r=target.frame;
            auto style=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST;
            items_.push_back(std::move(hint));auto& item=items_.back();
            item->hwnd=CreateWindowExW(style,previewClass,L"",WS_POPUP,int(r.l),int(r.t),int(r.width()),
                int(r.height()),nullptr,nullptr,c.hInstance,item.get());
            if(!item->hwnd){clear();throw std::runtime_error("Drop surface");}
        }
    }
    for(auto& i:items_) {
        bool selected=i->id==choice;
        if(!first && i->bright==selected && i->tooSmall==(selected && tooSmall))continue;
        i->bright=selected;i->tooSmall=selected && tooSmall;
        int opacity=std::clamp(p.opacity,15,90);
        BYTE alpha=BYTE((selected?std::min(95,opacity+18):std::max(12,opacity/2))*255/100);
        if(!SetLayeredWindowAttributes(i->hwnd,0,alpha,LWA_ALPHA)) {clear();throw std::runtime_error("Drop alpha");}
        if(visible) {
            if(first)ShowWindow(i->hwnd,SW_SHOWNOACTIVATE);
            if(selected)SetWindowPos(i->hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            InvalidateRect(i->hwnd,nullptr,FALSE);
        }
    }
    selected_=choice;tooSmall_=tooSmall;
}

thread_local Snap* Snap::observer_=nullptr;
void CALLBACK Snap::observe(HWINEVENTHOOK hook,DWORD what,HWND w,LONG which,LONG child,DWORD,DWORD) noexcept {
    auto self=observer_;
    if(!self || !w || !self->running() || !self->owner_)return;
    if(what==EVENT_OBJECT_SHOW || what==EVENT_OBJECT_LOCATIONCHANGE) {
        if(which!=OBJID_WINDOW || child!=CHILDID_SELF)return;
        if(what==EVENT_OBJECT_LOCATIONCHANGE) {
            if(!IsZoomed(w) || self->drag_)return;
            if(std::none_of(self->slots_.begin(),self->slots_.end(),[&](auto& a){return a.key.window==w;}))return;
        } else if(hook!=self->showEvents_ || GetAncestor(w,GA_ROOT)!=w)return;
    } else if(hook!=self->moveEvents_)return;
    PostMessageW(self->owner_,eventMsg,what,reinterpret_cast<LPARAM>(w));
}
void Snap::respond(Feedback f) const noexcept {if(owner_)PostMessageW(owner_,noticeMsg,unsigned(f),0);}
void Snap::hide() noexcept {
    if(owner_)KillTimer(owner_,dragTick);
    (void)release_.finish(DWORD(GetTickCount64()));
    preview_.clear();drag_.reset();
}
void Snap::stop() noexcept {
    enabled_=false;
    if(observer_==this)observer_=nullptr;
    if(moveEvents_)UnhookWinEvent(moveEvents_);
    if(showEvents_)UnhookWinEvent(showEvents_);
    moveEvents_=nullptr;showEvents_=nullptr;
    for(auto [thread,hook]:zoomEvents_) {
        (void)thread;UnhookWinEvent(hook);
    }
    zoomEvents_.clear();
    hide();
    if(owner_) {
        KillTimer(owner_,verifyTick);KillTimer(owner_,rememberTick);
        for(int i=0;i<10;++i) if(shortcuts_[i])UnregisterHotKey(owner_,firstNumber+i);
        RemovePropW(owner_,L"SMBDisplay.Zones");
        RemovePropW(owner_,L"SMBDisplay.ZoneKeys");
    }
    shortcuts_.fill(false);pending_.clear();opening_.clear();
}
void Snap::forget() noexcept {
    stop();slots_.clear();seen_.clear();loaded_=false;
}
void Snap::close() noexcept {
    forget();owner_=nullptr;
}
void Snap::configure(HWND owner,const Settings& cfg,const Screens& screens,const Book& book,const std::filesystem::path& file) {
    stop();
    if(data_!=file || book_.deskName!=book.deskName) {slots_.clear();seen_.clear();}
    owner_=owner;desk_=workspace(cfg,screens);data_=file;
    excluded_=cfg.prefs.pauseApps;
    book_=book;loaded_=true;
}
bool Snap::hasAllKeys() const noexcept {
    if(!enabled_ || !book_.hotkeys)return true;
    size_t needed=std::min(size_t(9),book_.profile().items.size());
    for(size_t i=0;i<=needed;++i)if(!shortcuts_[i])return false;
    return true;
}
void Snap::enable(bool on) {
    if(!on || !loaded_ || !owner_ || !safety_.active() || !book_.profile().enabled) {
        if(enabled_)stop();
        return;
    }
    if(running())return;
    stop();cleanup();generation_=safety_.ticket();
    if(!safety_.active())return;
    observer_=this;enabled_=true;
    moveEvents_=SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,nullptr,
        observe,0,0,eventFlags);
    if(!moveEvents_) {stop();respond(Feedback::NoHook);return;}
    auto& p=book_.profile();
    if(p.remember) {
        showEvents_=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,nullptr,observe,0,0,eventFlags);
        if(!showEvents_)respond(Feedback::NoHook);
    }
    if(p.maximize)for(auto& slot:slots_)if(!slot.key.elevated)zoomWatch(slot.key);
    if(book_.hotkeys) {
        for(size_t i=0;i<=std::min(size_t(9),p.items.size());++i)
            shortcuts_[i]=RegisterHotKey(owner_,firstNumber+int(i),book_.modifiers|MOD_NOREPEAT,
                                        unsigned('0')+unsigned(i))!=0;
        if(!hasAllKeys())respond(Feedback::NoHotkey);
        else SetPropW(owner_,L"SMBDisplay.ZoneKeys",reinterpret_cast<HANDLE>(UINT_PTR(1)));
    }
    if(!running()){stop();return;}
    SetPropW(owner_,L"SMBDisplay.Zones",reinterpret_cast<HANDLE>(UINT_PTR(1)));
}
void Snap::cleanup() {
    std::erase_if(slots_,[](auto& slot){return !slot.key.current();});
    std::erase_if(seen_,[](auto& key){return !key.current();});
    std::erase_if(zoomEvents_,[&](auto& entry){
        if(std::any_of(slots_.begin(),slots_.end(),[&](auto& x){return x.key.thread==entry.first;}))return false;
        UnhookWinEvent(entry.second);return true;
    });
}
void Snap::zoomWatch(const WindowRef& ref) {
    if(!ref.current() || zoomEvents_.size()>=64)return;
    for(auto& item:zoomEvents_)if(item.first==ref.thread)return;
    auto hook=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,nullptr,
                             observe,ref.process,ref.thread,eventFlags);
    if(hook)zoomEvents_.emplace_back(ref.thread,hook);
}
Assigned* Snap::find(const WindowRef& key) noexcept {
    auto pos=std::find_if(slots_.begin(),slots_.end(),[&](auto& item){return item.key==key;});
    return pos==slots_.end()?nullptr:&*pos;
}
void Snap::restored(const WindowRef& key) {
    std::erase_if(slots_,[&](auto& item){return item.key==key;});
    cleanup();
}
bool Snap::isExcluded(const WindowRef& key) const {
    if(excluded_.empty())return false;
    auto process=processName(key);
    if(process.empty())return true;
    for(auto& name:excluded_)if(!_wcsicmp(name.c_str(),process.c_str()))return true;
    return false;
}
void Snap::begin(HWND w) {
    if(!movingButton())return;
    // Some hosts report a title-bar child for one end of the system move.
    // Only a verified terminal root is eligible for this normalization.
    HWND root=GetAncestor(w,GA_ROOT);
    const bool child=root && root!=w;
    if(child)w=root;
    if(drag_ && drag_->key.window==w && !drag_->released && !drag_->endSeen)return;
    auto ref=compatible(w);
    if(!ref) {
        wchar_t cls[96]{};
        if(GetClassNameW(w,cls,int(std::size(cls))) &&
           (!wcscmp(cls,L"CASCADIA_HOSTING_WINDOW_CLASS") || !wcscmp(cls,L"ConsoleWindowClass"))) {
            DWORD pid{};
            DWORD thread=GetWindowThreadProcessId(w,&pid);
            WindowRef candidate{w,pid,thread};
            if(terminalIdentity(cls,processName(candidate))) {
                hide();
                drag_.emplace();drag_->key=candidate;
                if(!SetTimer(owner_,dragTick,16,nullptr))hide();
                else track();
            }
        }
        return;
    }
    if((child && !ref->terminal) || isExcluded(*ref))return;
    auto pt=cursor();auto frame=frameOf(w);
    if(!pt || !frame || hitBorder(w,*pt))return;
    hide();cleanup();
    std::erase_if(pending_,[&](auto& x){return x.slot.key==*ref;});
    drag_=DragGesture{*ref,frame->outer,originalSize(w,frame->outer),*pt,
                      IsZoomed(w)!=FALSE,false,false,true,false,0};
    release_.listen();
    if(!SetTimer(owner_,dragTick,16,nullptr)){hide();return;}
    track();
}
void Snap::track() {
    if(!running() || !drag_ || !drag_->key.current()){hide();return;}
    if(held(VK_ESCAPE)){hide();return;}
    auto& p=book_.profile();
    if(!drag_->eligible) {
        if(!movingButton()){hide();return;}
        if(modifierDown(p.modifier)) {respond(Feedback::TerminalAccess);hide();}
        return;
    }
    if(!movingButton()) {
        // The button and accessibility end can be delivered in either order.
        // Recover a missing END only for a confirmed move after the OS loop.
        auto now=GetTickCount64();
        if(!drag_->released)drag_->released=now;
        if(drag_->endSeen){end(drag_->key.window);return;}
        if(now-drag_->released>600){hide();return;}
        if(now-drag_->released>=90 && drag_->seenMove && !release_.watching()) {
            GUITHREADINFO info{};info.cbSize=sizeof(info);
            if(GetGUIThreadInfo(drag_->key.thread,&info) && !(info.flags&GUI_INMOVESIZE))
                end(drag_->key.window);
        }
        return;
    }
    if(drag_->endSeen) {
        if(GetTickCount64()-drag_->released>250)hide();
        return;
    }
    if(drag_->released){hide();return;}
    auto pos=cursor();
    if(!pos) {hide();return;}
    if(std::abs(pos->x-drag_->cursor.x)>2 || std::abs(pos->y-drag_->cursor.y)>2)drag_->seenMove=true;
    if(!modifierDown(p.modifier)) {preview_.clear();return;}
    auto choice=at(p,desk_,*pos);
    if(choice && choice->id!=drag_->inspected) {
        auto current=frameOf(drag_->key.window);
        auto target=resolve(*choice,p,desk_);
        drag_->inspected=choice->id;
        drag_->tooSmall=current && !fits(drag_->key.window,shellFrame(target.frame,current->border));
    }
    preview_.show(desk_,p,choice?choice->id:0,true,choice && drag_->tooSmall);
    drag_->shown=true;
}
void Snap::end(HWND w) {
    if(!drag_)return;
    if(drag_->key.window!=w) {
        if(!drag_->key.terminal || GetAncestor(w,GA_ROOT)!=drag_->key.window)return;
        w=drag_->key.window;
    }
    if(!drag_->eligible || !running() || !drag_->key.current() || held(VK_ESCAPE)){hide();return;}
    if(movingButton()) {
        if(!drag_->endSeen)drag_->released=GetTickCount64();
        drag_->endSeen=true;return;
    }
    auto drag=*drag_;
    auto sample=release_.finish(DWORD(GetTickCount64()));
    const auto& p=book_.profile();
    const bool modified=dropModifier(p.modifier,sample,modifierDown(p.modifier));
    auto pt=sample?std::optional<Point>{sample->point}:cursor();
    hide();
    if(!pt || (sample && sample->cancelled) || !running() || !drag.key.current())return;
    auto frame=frameOf(w);
    if(!frame || IsIconic(w))return;
    bool moved=drag.seenMove || !withinTolerance(frame->outer.l,drag.atStart.l,3) ||
               !withinTolerance(frame->outer.t,drag.atStart.t,3);
    // A DPI transition or a restored title bar can change the size during a move.
    if(!drag.fromZoom && !sameSize(frame->outer,drag.atStart) && !IsZoomed(w)) {
        bool xStable=withinTolerance(frame->outer.l,drag.atStart.l) || withinTolerance(frame->outer.r,drag.atStart.r);
        bool yStable=withinTolerance(frame->outer.t,drag.atStart.t) || withinTolerance(frame->outer.b,drag.atStart.b);
        if(xStable && yStable && !samePosition(frame->outer,drag.atStart))return;
    }
    if(!drag.fromZoom && samePosition(frame->outer,drag.atStart) && drag.seenMove)return;
    auto zone=at(p,desk_,*pt);
    auto action=decideDrop(drag,running(),movingButton(),modified,find(drag.key)!=nullptr,zone!=nullptr,moved);
    if(action==Drop::Snap && zone)moveTo(drag.key,zone->id,true,&drag);
    else if(action==Drop::Restore) {
        if(p.restore && !IsZoomed(w))restore(drag.key,*pt);
        else restored(drag.key);
    }
}

void Snap::schedule(PendingMove op) {
    std::erase_if(pending_,[&](auto& other){return other.slot.key==op.slot.key;});
    op.due=DWORD(GetTickCount64())+125;
    pending_.push_back(std::move(op));
    if(!SetTimer(owner_,verifyTick,65,nullptr)) {pending_.clear();respond(Feedback::Rejected);}
}
bool Snap::moveTo(const WindowRef& key,unsigned id,bool manual,const DragGesture* dragged) {
    if(!running() || !key.current() || (key.elevated && !manual) || isExcluded(key))return false;
    auto fresh=compatible(key.window);
    if(!fresh || *fresh!=key)return false;
    auto& p=book_.profile();
    auto zone=lookup(p,id);
    if(!zone)return false;
    auto target=resolve(*zone,p,desk_);
    if(!target.valid()){if(manual)respond(Feedback::Invalid);return false;}
    auto frame=frameOf(key.window);
    if(!frame)return false;
    bool zoomed=IsZoomed(key.window)!=FALSE;
    auto outer=shellFrame(target.frame,frame->border);
    if(!fits(key.window,outer)){if(manual)respond(Feedback::TooSmall);return false;}
    auto prior=find(key);
    auto original=dragged?dragged->restoreBounds:originalSize(key.window,frame->outer);
    Assigned slot{key,id,prior?prior->original:original,target.frame,
                   p.name,prior?prior->zoomed:(zoomed || (dragged && dragged->fromZoom))};
    if(!running() || !put(key,outer)){if(manual)respond(Feedback::Rejected);return false;}
    auto rollback=dragged?dragged->restoreBounds:frame->outer;
    schedule({std::move(slot),target.frame,rollback,false,manual});
    return true;
}
bool Snap::restore(const WindowRef& ref,std::optional<Point> mouse) {
    if(!running() || !ref.current() || isExcluded(ref))return false;
    auto slot=find(ref);
    if(!slot)return false;
    auto frame=frameOf(ref.window);
    if(!frame)return false;
    auto wanted=slot->original;
    if(mouse) wanted=restoreNear(slot->original,*mouse,desk_,frame->outer);
    else {
        bool placed=false;
        for(auto& s:desk_.displays) if(s.clear(wanted))placed=true;
        for(auto& pair:desk_.extras)if(pair.second.clear(wanted))placed=true;
        if(!placed)wanted=restoreNear(wanted,frame->visible.centre(),desk_,frame->outer);
    }
    if(!usable(wanted) || samePosition(wanted,frame->outer)) {restored(ref);return true;}
    if(!fits(ref.window,wanted) || !running() || !put(ref,wanted))return false;
    schedule({*slot,wanted,frame->outer,true,false});return true;
}
void Snap::postApply(const PendingMove& op) {
    if(op.restoring){restored(op.slot.key);return;}
    if(op.manual && op.slot.key.terminal)++terminalSnaps_;
    if(auto prior=find(op.slot.key))*prior=op.slot;
    else {
        if(slots_.size()>=128)slots_.erase(slots_.begin());
        slots_.push_back(op.slot);
    }
    auto& p=book_.profile();
    if(op.slot.key.elevated)return; // Same-level elevated Terminal is gesture-only.
    if(p.maximize)zoomWatch(op.slot.key);
    if(p.remember && op.manual) {
        auto process=processName(op.slot.key);
        if(!process.empty() && remember(p,process,op.slot.zone)) {
            try {saveBook(data_,book_);}
            catch(...) {respond(Feedback::CannotSave);}
        }
    }
}
void Snap::verify() {
    if(!running()){stop();return;}
    DWORD now=DWORD(GetTickCount64());
    std::vector<PendingMove> todo;
    todo.swap(pending_);
    for(auto& op:todo) {
        auto ref=op.slot.key;
        if(!ref.current() || (drag_ && drag_->key==ref) || IsIconic(ref.window)) continue;
        if(int(now-op.due)<0) {pending_.push_back(std::move(op));continue;}
        auto actual=frameOf(ref.window);
        if(!actual || !running())continue;
        auto r=op.restoring?actual->outer:actual->visible;
        bool clear=true,gridFit=false;
        Rect request=op.desired;
        if(!op.restoring) {
            auto z=lookup(book_.profile(),op.slot.zone);
            clear=z && desk_.get(z->front,z->extra).clear(r);
            if(z && ref.terminal) {
                auto bounds=resolve(*z,book_.profile(),desk_);
                if(!bounds.valid())continue;
                auto dpi=GetDpiForWindow(ref.window);
                gridFit=acceptsGrid(r,op.desired,bounds.area,desk_.get(z->front,z->extra),dpi);
                clear=clear && bounds.area.includes(r);
                request=shrinkGridRequest(op.desired,r,bounds.area,dpi);
            }
        }
        if(clear && !IsZoomed(ref.window) && (samePosition(r,op.desired) || gridFit)) {
            if(!op.restoring)op.slot.placed=r;
            postApply(op);continue;
        }
        // A different DPI can change non-client borders after the first placement.
        if(op.retries<2 && !op.restoring && !movingButton()) {
            auto retry=shellFrame(request,actual->border);
            if(fits(ref.window,retry) && running() && put(ref,retry)) {
                ++op.retries;op.due=now+160;pending_.push_back(std::move(op));continue;
            }
        }
        if(!op.restoring && running() && !movingButton()) {
            put(ref,op.rollback);
            if(op.manual)respond(Feedback::Rejected);
        }
    }
    if(pending_.empty())KillTimer(owner_,verifyTick);
}
void Snap::reopen() {
    KillTimer(owner_,rememberTick);
    auto opens=std::move(opening_);opening_.clear();
    if(!running() || !book_.profile().remember || drag_)return;
    for(auto& item:opens) {
        if(item.elevated || !item.current() || find(item) || IsZoomed(item.window) || !compatible(item.window))continue;
        auto zone=remembered(book_.profile(),processName(item));
        if(zone)moveTo(item,zone,false);
    }
}
void Snap::event(DWORD type,HWND w) {
    if(!running())return;
    if(type==EVENT_SYSTEM_MOVESIZESTART) {begin(w);return;}
    if(type==EVENT_SYSTEM_MOVESIZEEND) {end(w);return;}
    if(type==EVENT_OBJECT_LOCATIONCHANGE && book_.profile().maximize && IsZoomed(w)) {
        if(drag_ || movingButton())return;
        for(auto& slot:slots_) if(slot.key.window==w && slot.key.current() && slot.profile==book_.profile().name) {
            if(std::none_of(pending_.begin(),pending_.end(),[&](auto& op){return op.slot.key==slot.key;}))
                moveTo(slot.key,slot.zone,false);
            return;
        }
    }
    if(type==EVENT_OBJECT_SHOW && book_.profile().remember && opening_.size()<32 && !drag_) {
        auto window=compatible(w);if(!window || window->elevated || isExcluded(*window) || find(*window))return;
        cleanup();
        if(std::find(seen_.begin(),seen_.end(),*window)!=seen_.end())return;
        if(seen_.size()>=256)seen_.erase(seen_.begin());
        seen_.push_back(*window);opening_.push_back(*window);
        if(!SetTimer(owner_,rememberTick,360,nullptr))opening_.clear();
    }
}
bool Snap::handle(UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==eventMsg) {
        try {event(DWORD(wp),reinterpret_cast<HWND>(lp));}
        catch(...) {stop();respond(Feedback::Rejected);}
        return true;
    }
    if(msg==WM_TIMER && (wp==dragTick || wp==verifyTick || wp==rememberTick)) {
        try {
            if(!running()) {stop();return true;}
            if(wp==dragTick)track();else if(wp==verifyTick)verify();else reopen();
        }catch(...) {stop();respond(Feedback::Rejected);}
        return true;
    }
    if(msg!=WM_HOTKEY || wp<firstNumber || wp>=firstNumber+10)return false;
    auto i=unsigned(wp-firstNumber);
    if(!running() || !shortcuts_[i] || drag_ || movingButton() || !book_.hotkeys ||
       unsigned(HIWORD(lp))!=unsigned('0')+i ||
       (unsigned(LOWORD(lp))&~unsigned(MOD_NOREPEAT))!=book_.modifiers)return true;
    auto ref=compatible(GetForegroundWindow());
    if(!ref || isExcluded(*ref)){respond(Feedback::Restricted);return true;}
    if(i==0) {
        if(!restore(*ref))respond(Feedback::NoPrevious);
    } else if(i<=book_.profile().items.size())moveTo(*ref,book_.profile().items[i-1].id,true);
    return true;
}
void Snap::reflow() {
    if(!running() || !book_.profile().reflow)return;
    auto copy=slots_;
    for(auto& a:copy) {
        if(!a.key.current() || a.profile!=book_.profile().name || IsIconic(a.key.window))continue;
        auto frame=frameOf(a.key.window);
        if(frame && samePosition(a.placed,frame->visible))moveTo(a.key,a.zone,false);
    }
}
} // namespace smb::zones
