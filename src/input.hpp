#pragma once
#include "safety.hpp"
#include <optional>

namespace smb {
// Unaccelerated device counts are a last resort only when desktop coordinates
// have already stopped at a physical side. Tangential movement belongs to Win32.
class EdgeIntent {
    Edge previous_=Edge::None;
    DWORD last_{};
public:
    Point observe(Rect front,Point pixel,Point raw,DWORD time,DWORD lastX,DWORD lastY,bool bottom=false) noexcept;
    void reset() noexcept { previous_=Edge::None;last_=0; }
};
bool desktopOverlay(std::wstring_view windowClass,std::wstring_view image) noexcept;
bool coversDesktop(RECT window,RECT monitor,bool maximized,LONG_PTR style) noexcept;
struct Stats {
    unsigned long long moves{},crossings{},rawFallbacks{},stops{},maxTicks{},totalTicks{},focusChanges{},edgeSamples{},dragClips{},terminalCrossings{};
    double meanUs() const noexcept;
    double peakUs() const noexcept;
};
// One button-up snapshot during a system drag. The hook never waits for
// the consumer and never intercepts a button or installs a keyboard hook.
struct DropSample {
    Point point{};
    DWORD time{};
    unsigned modifiers{};
    bool cancelled=false;
};
class DropCapture {
    SRWLOCK lock_=SRWLOCK_INIT;
    std::atomic<bool> watching_{};
    std::optional<DropSample> sample_;
public:
    bool watching() const noexcept {return watching_.load();}
    void listen() noexcept;
    void record(DropSample sample) noexcept;
    std::optional<DropSample> finish(DWORD now) noexcept;
};
class Input {
    Safety& safety_;
    Settings config_;
    Screens screens_;
    Layout geometry_;
    std::thread worker_;
    HANDLE ready_{};
    std::atomic<DWORD> tid_{};
    std::atomic<bool> closing_{},installed_{};
    std::atomic<unsigned long long> moves_{},crossings_{},fallbacks_{},stops_{},peak_{},total_{};
    std::atomic<unsigned long long> focusChanges_{},edgeSamples_{},dragClips_{},terminalCrossings_{};
    HHOOK hook_{};
    HWND rawWindow_{};
    DWORD lastX_{},lastY_{};
    ULONGLONG checkTime_{};
    Motion motion_{};
    EdgeIntent intent_;
    Point precise_{};
    POINT expected_{};
    RECT desktop_{};
    HWND checked_{};
    bool terminalFocus_=false,overlayFocus_=false;
    bool have_{},warping_{},pending_{};
    unsigned mismatches_{};
    static thread_local Input* current_;
    static LRESULT CALLBACK hook(int,WPARAM,LPARAM) noexcept;
    static LRESULT CALLBACK sink(HWND,UINT,WPARAM,LPARAM) noexcept;
    void raw(HRAWINPUT id) noexcept;
    void run() noexcept;
    void serve();
    bool apply(POINT origin,Point delta,bool raw) noexcept;
    bool eligible(POINT& p) noexcept;
    void checkContext(bool fast=false);
    void fail(Reason why) noexcept;
public:
    DropCapture release;
    explicit Input(Safety& safety):safety_(safety) {}
    ~Input();
    Input(const Input&)=delete;
    Input& operator=(const Input&)=delete;
    bool begin(const Settings&,const Screens&,unsigned permit,bool trial);
    void end() noexcept;
    static bool contextAvailable(bool pauseFullScreen=true) noexcept;
    bool installed() const noexcept {return installed_.load();}
    Stats stats() const noexcept;
};
} // namespace smb
