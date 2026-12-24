#include "photo.hpp"
#include "zones.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dwmapi.h>
#include <windowsx.h>

namespace smb::photo {
namespace {
constexpr wchar_t pickerClass[]=L"SIMBA.SMBDisplay.PhotoPicker";
constexpr size_t maxPixels=96u*1024*1024;
constexpr auto pink=RGB(250,126,193);
RECT local(Rect r,Rect host) noexcept {
    return {LONG(r.l-host.l),LONG(r.t-host.t),LONG(r.r-host.l),LONG(r.b-host.t)};
}
bool usable(Rect r) noexcept {
    for(double n:{r.l,r.t,r.r,r.b})
        if(!std::isfinite(n) || std::abs(n)>1000000 || n!=std::floor(n))return false;
    return r.width()>=1 && r.height()>=1 && r.width()<=32767 && r.height()<=32767 &&
           r.width()*r.height()<=maxPixels;
}
BOOL CALLBACK visit(HWND w,LPARAM data) noexcept {
    auto& windows=*reinterpret_cast<std::vector<Rect>*>(data);
    if(windows.size()>=512 || !IsWindowVisible(w) || IsIconic(w) || GetShellWindow()==w ||
       GetDesktopWindow()==w || (GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TRANSPARENT))return TRUE;
    DWORD pid{};GetWindowThreadProcessId(w,&pid);
    if(pid==GetCurrentProcessId())return TRUE;
    wchar_t cls[96]{};GetClassNameW(w,cls,int(std::size(cls)));
    if(!wcscmp(cls,L"Progman") || !wcscmp(cls,L"WorkerW") || !wcscmp(cls,L"tooltips_class32"))return TRUE;
    RECT r{};DWORD hidden{};
    if(SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&hidden,sizeof(hidden))) && hidden)return TRUE;
    if(FAILED(DwmGetWindowAttribute(w,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof(r))) && !GetWindowRect(w,&r))
        return TRUE;
    if(r.right-r.left>=4 && r.bottom-r.top>=4)
        windows.push_back({double(r.left),double(r.top),double(r.right),double(r.bottom)});
    return TRUE;
}
}
Chord binding(CaptureKeys keys,unsigned i) noexcept {
    if(i>=keyCount)return {};
    auto key=i<2?(keys.print?Chord{0,VK_SNAPSHOT}:Chord{}):photoKey(keys.macro);
    // Shift temporarily changes numpad 0 to Insert on many keyboards.
    if(key.key && (i&1))key.mods|=key.key==VK_NUMPAD0?MOD_CONTROL:MOD_SHIFT;
    return key;
}
std::optional<Mode> requested(CaptureKeys keys,unsigned registered,WPARAM wp,LPARAM lp) noexcept {
    if(wp<firstPhoto || wp>=firstPhoto+keyCount)return {};
    auto i=unsigned(wp-firstPhoto);auto k=binding(keys,i);
    if(!(registered&(1u<<i)) || !k.key || HIWORD(lp)!=k.key ||
       (LOWORD(lp)&~unsigned(MOD_NOREPEAT))!=k.mods)return {};
    return i&1?Mode::Window:Mode::Rectangle;
}
unsigned Shortcuts::missing() const noexcept {
    if(!owner_)return 0;
    unsigned expected=0;
    for(unsigned i=0;i<keyCount;++i)if(binding(configured_,i).key)expected|=1u<<i;
    return expected&~mask_;
}
void Shortcuts::bind(HWND owner,CaptureKeys keys) noexcept {
    if(!owner)return;
    if(owner_==owner && configured_==keys && !missing())return;
    release();configured_=keys;owner_=owner;
    for(unsigned i=0;i<keyCount;++i) {
        auto k=binding(keys,i);
        if(k.key && RegisterHotKey(owner_,firstPhoto+int(i),k.mods|MOD_NOREPEAT,k.key))mask_|=1u<<i;
    }
}
void Shortcuts::release() noexcept {
    if(owner_)for(unsigned i=0;i<keyCount;++i)if(mask_&(1u<<i))UnregisterHotKey(owner_,firstPhoto+int(i));
    owner_=nullptr;mask_=0;
}
void Selection::start(Point p) noexcept {
    if(!desktop.has(p))return;
    anchor=p;update(p);
}
void Selection::update(Point p) noexcept {
    area={};
    if(mode==Mode::Window) {
        for(auto win:windows)if(win.has(p)){area=zones::intersect(desktop,win);break;}
    } else if(anchor) {
        area=zones::intersect(desktop,{std::min(anchor->x,p.x),std::min(anchor->y,p.y),
                                     std::max(anchor->x,p.x)+1,std::max(anchor->y,p.y)+1});
    }
}
bool Selection::valid() const noexcept {
    return anchor && area.width()>=2 && area.height()>=2 && desktop.includes(area) && usable(area);
}
size_t imageBytes(Rect r) noexcept {
    if(!usable(r))return 0;
    return size_t(r.width())*size_t(r.height())*sizeof(DWORD);
}
HGLOBAL crop(std::span<const DWORD> source,Rect screen,Rect area) noexcept {
    auto bytes=imageBytes(area);
    if(!bytes || !imageBytes(screen) || source.size_bytes()<imageBytes(screen) || !screen.includes(area))return nullptr;
    auto handle=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(BITMAPINFOHEADER)+bytes);
    if(!handle)return nullptr;
    auto header=static_cast<BITMAPINFOHEADER*>(GlobalLock(handle));
    if(!header){GlobalFree(handle);return nullptr;}
    *header={sizeof(BITMAPINFOHEADER),LONG(area.width()),LONG(area.height()),1,32,BI_RGB,DWORD(bytes),0,0,0,0};
    auto dest=reinterpret_cast<DWORD*>(header+1);
    auto start=size_t(area.t-screen.t)*size_t(screen.width())+size_t(area.l-screen.l);
    const auto w=size_t(area.width()),h=size_t(area.height());
    for(size_t y=0;y<h;++y) {
        auto row=source.data()+start+(h-1-y)*size_t(screen.width());
        for(size_t x=0;x<w;++x)dest[y*w+x]=row[x]|0xff000000u;
    }
    GlobalUnlock(handle);return handle;
}
bool Picker::snapshot(const Screens& screens) {
    if(screens.empty())return false;
    Rect bounds=screens.front().area;
    displays_.clear();
    for(const auto& s:screens) {
        if(!usable(s.area))return false;
        displays_.push_back(s.area);bounds=zones::united(bounds,s.area);
    }
    if(!imageBytes(bounds))return false;
    selection_.desktop=bounds;
    auto desktop=GetDC(nullptr);if(!desktop)return false;
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),LONG(bounds.width()),-LONG(bounds.height()),1,32,BI_RGB,0,0,0,0,0};
    memory_=CreateCompatibleDC(desktop);
    void* bits{};
    if(!memory_){ReleaseDC(nullptr,desktop);return false;}
    bitmap_=CreateDIBSection(desktop,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!bitmap_ || !bits){ReleaseDC(nullptr,desktop);return false;}
    previous_=SelectObject(memory_,bitmap_);
    if(!previous_ || previous_==HGDI_ERROR){ReleaseDC(nullptr,desktop);return false;}
    pixels_=static_cast<DWORD*>(bits);
    // Never copy uninitialized bytes from gaps in the virtual desktop.
    std::memset(bits,0,imageBytes(bounds));
    bool ok=true;
    for(auto r:displays_) {
        auto pos=local(r,bounds);
        if(!BitBlt(memory_,pos.left,pos.top,int(r.width()),int(r.height()),
                   desktop,int(r.l),int(r.t),SRCCOPY|CAPTUREBLT)){ok=false;break;}
    }
    if(!GdiFlush())ok=false;
    ReleaseDC(nullptr,desktop);
    return ok;
}
bool Picker::allowed() const noexcept {
    return safety_ && safety_->active() && safety_->ticket()==ticket_;
}
bool Picker::open(HWND owner,const Screens& screens,Mode mode,const Safety& safety) {
    if(window_ || !safety.active())return false;
    owner_=owner;safety_=&safety;ticket_=safety.ticket();ending_=false;
    selection_={};selection_.mode=mode;
    if(mode==Mode::Window) {
        selection_.windows.reserve(512);
        if(!EnumWindows(visit,reinterpret_cast<LPARAM>(&selection_.windows))) {close();return false;}
    }
    if(!snapshot(screens) || !allowed()){close();return false;}
    WNDCLASSW c{};c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=pickerClass;c.lpfnWndProc=proc;
    if(!RegisterClassW(&c) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){close();return false;}
    auto r=selection_.desktop;
    POINT p{};GetCursorPos(&p);selection_.update({double(p.x),double(p.y)});
    window_=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,pickerClass,L"SMB Display | Foto",
        WS_POPUP,int(r.l),int(r.t),int(r.width()),int(r.height()),nullptr,nullptr,c.hInstance,this);
    if(!window_ || !allowed()){close();return false;}
    BOOL noTransitions=TRUE;
    DwmSetWindowAttribute(window_,DWMWA_TRANSITIONS_FORCEDISABLED,&noTransitions,sizeof(noTransitions));
    ShowWindow(window_,SW_SHOW);SetForegroundWindow(window_);SetFocus(window_);
    if(!allowed() || GetForegroundWindow()!=window_){close();return false;}
    shown_=true;UpdateWindow(window_);
    return true;
}
void Picker::close() noexcept {
    ending_=true;shown_=false;
    if(window_) {
        if(GetCapture()==window_)ReleaseCapture();
        DestroyWindow(window_);window_=nullptr;
    }
    if(memory_ && previous_ && previous_!=HGDI_ERROR)SelectObject(memory_,previous_);
    previous_=nullptr;
    if(bitmap_)DeleteObject(bitmap_);
    if(memory_)DeleteDC(memory_);
    memory_=nullptr;bitmap_=nullptr;pixels_=nullptr;
    selection_={};displays_.clear();owner_=nullptr;safety_=nullptr;
}
void Picker::select(Point p) {
    auto old=selection_.area;
    selection_.update(p);
    if(selection_.area==old)return;
    // Repaint only changed strips when dragging a large selection at high DPI.
    const auto shared=zones::intersect(old,selection_.area);
    for(auto r:{old,selection_.area})if(usable(r)) {
        auto box=local(r,selection_.desktop);InflateRect(&box,4,4);
        if(shared.width()<=8 || shared.height()<=8) {InvalidateRect(window_,&box,FALSE);continue;}
        auto common=local(shared,selection_.desktop);InflateRect(&common,-3,-3);
        const RECT strips[]={{box.left,box.top,box.right,common.top},
                             {box.left,common.bottom,box.right,box.bottom},
                             {box.left,common.top,common.left,common.bottom},
                             {common.right,common.top,box.right,common.bottom}};
        for(const auto& strip:strips)InvalidateRect(window_,&strip,FALSE);
    }
}
void Picker::finish(bool confirm) {
    if(ending_)return;
    ending_=true;
    unsigned result=0;
    if(confirm && allowed() && selection_.valid() && pixels_) {
        result=2;
        const auto desktop=selection_.desktop;
        auto handle=crop({pixels_,imageBytes(desktop)/sizeof(DWORD)},desktop,selection_.area);
        if(handle) {
            if(allowed() && OpenClipboard(owner_)) {
                if(allowed() && EmptyClipboard() && SetClipboardData(CF_DIB,handle)) {handle=nullptr;result=1;}
                CloseClipboard();
            }
            if(handle)GlobalFree(handle);
        }
    }
    if(GetCapture()==window_)ReleaseCapture();
    ShowWindow(window_,SW_HIDE);
    PostMessageW(owner_,done,result,reinterpret_cast<LPARAM>(window_));
}
void Picker::paint(HDC dc,const RECT& paintRect) const {
    if(!memory_)return;
    auto bounds=selection_.desktop;
    auto area=selection_.area;
    auto selection=local(area,bounds);
    auto w=paintRect.right-paintRect.left,h=paintRect.bottom-paintRect.top;
    if(w<=0 || h<=0)return;
    // All drawing goes to the overlay. The frozen DIB used for the clipboard
    // never contains the dim layer, outline or helper text.
    BitBlt(dc,paintRect.left,paintRect.top,w,h,memory_,paintRect.left,paintRect.top,SRCCOPY);
    auto old=SaveDC(dc);
    if(usable(area))ExcludeClipRect(dc,selection.left,selection.top,selection.right,selection.bottom);
    auto tint=CreateCompatibleDC(dc);
    if(tint) {
        auto pixel=CreateCompatibleBitmap(dc,1,1);
        if(pixel) {
            auto previous=SelectObject(tint,pixel);
            SetPixelV(tint,0,0,RGB(9,13,20));
            AlphaBlend(dc,paintRect.left,paintRect.top,w,h,tint,0,0,1,1,{AC_SRC_OVER,0,112,0});
            SelectObject(tint,previous);DeleteObject(pixel);
        }
        DeleteDC(tint);
    }
    RestoreDC(dc,old);
    auto ink=CreateSolidBrush(pink);
    if(usable(area) && ink) {
        InflateRect(&selection,1,1);FrameRect(dc,&selection,ink);
        InflateRect(&selection,1,1);FrameRect(dc,&selection,ink);
    }
    if(ink)DeleteObject(ink);
    if(selection_.anchor)return;
    auto paper=CreateSolidBrush(RGB(24,28,35));
    auto font=CreateFontW(-16,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto prev=font?SelectObject(dc,font):nullptr;
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(247,236,244));
    for(auto display:displays_) {
        auto box=local(display,bounds);
        auto x=(box.left+box.right)/2;
        RECT hint{x-240,box.top+24,x+240,box.top+66};
        if(paper)FillRect(dc,&hint,paper);
        DrawTextW(dc,selection_.mode==Mode::Rectangle?
            L"Foto   /   Retângulo      Arraste para copiar     ·     Esc cancela":
            L"Foto   /   Janela      Clique para copiar     ·     Esc cancela",
            -1,&hint,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX);
    }
    if(prev)SelectObject(dc,prev);
    if(font)DeleteObject(font);
    if(paper)DeleteObject(paper);
}
LRESULT CALLBACK Picker::proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto instance=reinterpret_cast<Picker*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        instance=static_cast<Picker*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(w,GWLP_USERDATA,LPARAM(instance));
    }
    if(!instance)return DefWindowProcW(w,msg,wp,lp);
    try {return instance->message(w,msg,wp,lp);}
    catch(...) {if(instance->shown_)instance->finish(false);return 0;}
}
LRESULT Picker::message(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};auto dc=BeginPaint(w,&ps);
        if(dc)paint(dc,ps.rcPaint);
        EndPaint(w,&ps);return 0;
    }
    if(msg==WM_SETCURSOR) {
        SetCursor(LoadCursorW(nullptr,selection_.mode==Mode::Rectangle?IDC_CROSS:IDC_HAND));return TRUE;
    }
    if(!shown_ || ending_)return DefWindowProcW(w,msg,wp,lp);
    auto desktop=selection_.desktop;
    const Point p{desktop.l+GET_X_LPARAM(lp),desktop.t+GET_Y_LPARAM(lp)};
    switch(msg) {
    case WM_MOUSEMOVE:select(p);return 0;
    case WM_LBUTTONDOWN:
        if(!allowed()){finish(false);return 0;}
        selection_.start(p);SetCapture(w);
        InvalidateRect(w,nullptr,FALSE);return 0;
    case WM_LBUTTONUP:
        if(selection_.anchor && GetCapture()==w) {
            auto clicked=selection_.area;
            select(p);
            if(selection_.mode==Mode::Window && (!clicked.has(*selection_.anchor) || !selection_.area.has(*selection_.anchor))) {
                finish(false);return 0;
            }
            finish(true);
        }
        return 0;
    case WM_KEYDOWN:if(wp==VK_ESCAPE)finish(false);return 0;
    case WM_ACTIVATE:if(LOWORD(wp)==WA_INACTIVE)finish(false);return 0;
    case WM_CAPTURECHANGED:if(selection_.anchor)finish(false);return 0;
    case WM_RBUTTONDOWN:case WM_CLOSE:case WM_CANCELMODE:case WM_DISPLAYCHANGE:
        finish(false);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
} // namespace smb::photo
