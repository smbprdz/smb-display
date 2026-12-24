#pragma once
#include "profiles.hpp"
#include "input.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace smb::zones {
constexpr UINT eventMsg=WM_APP+121;
constexpr UINT noticeMsg=WM_APP+122;
constexpr UINT_PTR dragTick=5201,verifyTick=5202,rememberTick=5203;
constexpr int firstNumber=0x4660;
enum class Feedback:unsigned { None, Invalid, Restricted, TooSmall, Rejected, CannotSave, Conflicts, NoHotkey, NoHook, NoPrevious, TerminalAccess };
const wchar_t* feedback(Feedback);
struct Frame {
    Rect outer{},visible{};
    Insets border{};
};
struct WindowRef {
    HWND window{};
    DWORD process{},thread{};
    bool terminal=false,elevated=false;
    bool current() const noexcept;
    bool operator==(const WindowRef&)const=default;
};
struct Assigned {
    WindowRef key;
    unsigned zone{};
    Rect original{},placed{};
    std::wstring profile;
    bool zoomed=false;
};
struct DragGesture {
    WindowRef key;
    Rect atStart{},restoreBounds{};
    Point cursor{};
    bool fromZoom=false,cancelled=false,shown=false,eligible=false,seenMove=false;
    ULONGLONG released{};
    bool endSeen=false;
    unsigned inspected=0;
    bool tooSmall=false;
};
struct PendingMove {
    Assigned slot;
    Rect desired{},rollback{};
    bool restoring=false,manual=false;
    int retries=0;
    DWORD due{};
};
enum class Drop { Ignore, Restore, Snap };
Drop decideDrop(const DragGesture&,bool enabled,bool down,bool modifierHeld,bool known,bool target,bool moved);
bool modifierDown(Modifier);
bool dropModifier(Modifier key,const std::optional<DropSample>& sample,bool live) noexcept;
bool terminalIdentity(std::wstring_view cls,std::wstring_view exe) noexcept;
bool isBorder(int hit) noexcept;
bool terminalPeer(bool hostElevated,bool targetElevated,DWORD host,DWORD target,
                  bool sameUser,bool sameSession) noexcept;
bool acceptsGrid(Rect actual,Rect desired,Rect area,const Surface& screen,UINT dpi) noexcept;
Rect shrinkGridRequest(Rect desired,Rect actual,Rect area,UINT dpi) noexcept;
std::optional<Frame> frameOf(HWND w) noexcept;
Rect restoreNear(Rect original,Point cursor,const Desk&,Rect current) noexcept;
std::optional<WindowRef> compatible(HWND w,bool ownTest=false) noexcept;
bool fits(HWND w,Rect outer) noexcept;
bool put(const WindowRef&,Rect outer,bool restoreZoom=true) noexcept;

class HintWindows {
    struct Item { HWND hwnd{};unsigned id{},color{};std::wstring text; bool bright=false,tooSmall=false;};
    std::vector<std::unique_ptr<Item>> items_;
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM) noexcept;
    unsigned selected_=0;
    bool tooSmall_=false;
public:
    HintWindows()=default;
    HintWindows(const HintWindows&)=delete;
    HintWindows& operator=(const HintWindows&)=delete;
    ~HintWindows(){clear();}
    void clear() noexcept;
    void show(const Desk&,const Profile&,unsigned choice,bool visible=true,bool tooSmall=false);
    size_t count() const noexcept {return items_.size();}
};

class Snap {
    const Safety& safety_;
    DropCapture& release_;
    HWND owner_{};
    Desk desk_;
    Book book_;
    std::filesystem::path data_;
    std::vector<std::wstring> excluded_;
    HWINEVENTHOOK moveEvents_{},showEvents_{};
    std::vector<std::pair<DWORD,HWINEVENTHOOK>> zoomEvents_;
    std::array<bool,10> shortcuts_{};
    bool enabled_{},loaded_{};
    std::optional<DragGesture> drag_;
    HintWindows preview_;
    std::vector<Assigned> slots_;
    std::vector<PendingMove> pending_;
    std::vector<WindowRef> opening_;
    std::vector<WindowRef> seen_;
    unsigned generation_{};
    unsigned terminalSnaps_{};
    static thread_local Snap* observer_;
    static void CALLBACK observe(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) noexcept;
    void begin(HWND);
    void track();
    void end(HWND);
    void hide() noexcept;
    void schedule(PendingMove);
    void verify();
    void restored(const WindowRef&);
    void respond(Feedback) const noexcept;
    Assigned* find(const WindowRef&) noexcept;
    void cleanup();
    void event(DWORD,HWND);
    bool isExcluded(const WindowRef&) const;
    void zoomWatch(const WindowRef&);
    void reopen();
    void postApply(const PendingMove&);
    bool moveTo(const WindowRef&,unsigned id,bool manual,const DragGesture* dragged=nullptr);
    bool restore(const WindowRef&,std::optional<Point> mouse={});
public:
    Snap(const Safety& channel,DropCapture& release):safety_(channel),release_(release){}
    Snap(const Snap&)=delete;Snap& operator=(const Snap&)=delete;
    ~Snap(){close();}
    void configure(HWND owner,const Settings&,const Screens&,const Book&,const std::filesystem::path&);
    void enable(bool active);
    void stop() noexcept;
    void close() noexcept;
    void forget() noexcept;
    bool running() const noexcept {return enabled_ && safety_.active() && safety_.ticket()==generation_;}
    bool hasAllKeys() const noexcept;
    bool handle(UINT,WPARAM,LPARAM);
    const Book& settings()const {return book_;}
    void reflow();
    size_t tracked()const {return slots_.size();}
    unsigned terminalSnaps()const {return terminalSnaps_;}
};
} // namespace smb::zones
