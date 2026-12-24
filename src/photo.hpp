#pragma once
#include "safety.hpp"
#include <array>
#include <optional>
#include <span>

namespace smb::photo {
enum class Mode { Rectangle, Window };
constexpr UINT done=WM_APP+145;
constexpr int firstPhoto=0x4810;
constexpr unsigned keyCount=4;
Chord binding(CaptureKeys,unsigned index) noexcept;
std::optional<Mode> requested(CaptureKeys,unsigned registered,WPARAM,LPARAM) noexcept;
class Shortcuts {
    HWND owner_{};
    CaptureKeys configured_;
    unsigned mask_{};
public:
    unsigned active() const noexcept {return mask_;}
    unsigned missing() const noexcept;
    void bind(HWND,CaptureKeys) noexcept;
    void release() noexcept;
    std::optional<Mode> action(WPARAM key,LPARAM value) const noexcept {
        return requested(configured_,mask_,key,value);
    }
};
struct Selection {
    Mode mode{};
    Rect desktop{};
    std::vector<Rect> windows;
    std::optional<Point> anchor;
    Rect area{};
    void start(Point p) noexcept;
    void update(Point p) noexcept;
    bool valid() const noexcept;
};
size_t imageBytes(Rect bounds) noexcept;
// Construct a bottom-up 32-bit CF_DIB from a top-down frozen desktop.
// The caller owns the HGLOBAL until SetClipboardData accepts it.
HGLOBAL crop(std::span<const DWORD> pixels,Rect screen,Rect area) noexcept;
class Picker {
    HWND owner_{},window_{};
    Selection selection_;
    HDC memory_{};
    HBITMAP bitmap_{};
    HGDIOBJ previous_{};
    DWORD* pixels_{};
    std::vector<Rect> displays_;
    bool ending_{},shown_{};
    const Safety* safety_{};
    unsigned ticket_{};
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM) noexcept;
    LRESULT message(HWND,UINT,WPARAM,LPARAM);
    void paint(HDC,const RECT&) const;
    void select(Point);
    void finish(bool confirm);
    bool allowed() const noexcept;
    bool snapshot(const Screens&);
public:
    Picker()=default;
    Picker(const Picker&)=delete;
    Picker& operator=(const Picker&)=delete;
    ~Picker(){close();}
    bool open(HWND owner,const Screens&,Mode,const Safety&);
    void close() noexcept;
    HWND handle() const noexcept {return window_;}
    bool visible() const noexcept {return window_!=nullptr;}
};
} // namespace smb::photo
