#pragma once
#include "profiles.hpp"
#include "ui.hpp"
#include <memory>
#include <utility>

namespace smb::zones {
constexpr UINT openStudio=WM_APP+99;
constexpr UINT wmFinishZones=WM_APP+100;
constexpr UINT wmZonesFailed=WM_APP+101;
enum class Action : int {
    Nil, Close, Cancel, Apply, Undo, Redo, Rear, Front, Profile, New, Copy, Rename, Delete, Import, Export,
    Presets, DrawZone, Magnetic, SelectAll, Clear, Focus,
    TabZone, TabCursor, TabLayout, TabProfiles, TabOptions, TabDesks, TabDocks, TabPhotos,
    DeskMenu, DeskCopy, DeskRename, DeskDelete, Recognize, PickExtra, PickHost, ExtraZones,
    DockLeft, DockRight, DockTop, DockBottom, NativeDock, PickBand, PhotoPrint, PhotoMacro,
    Next, Previous, Name, Lock, Color, AnchorType, Aspect,
    SplitX, SplitY, Join, CopyZone, Erase, EqualX, EqualY, Pick,
    Active, ModifierType, GapDown, GapUp, PadDown, PadUp, OpacityDown, OpacityUp,
    Adapt, Reflow, Preserve, Maximize, RememberApps, ClearRules, RestoreProfile, NumberKeys, NumberMods, EditorHotkey,
    UndoApplied, SelectNotebook, Redraw, AddBlock, RemoveBlock, ResetPhysical, Labels,
    LeftLess, LeftMore, TopLess, TopMore, RightLess, RightMore, BottomLess, BottomMore,
    PassLeft, PassRight, PassTop, GainLess, GainMore, ForceLess, ForceMore, LockLess, LockMore,
    Raw, PauseFull, PauseApp, NextApp, RemoveApp, StopHotkey, PickRear, PickFront,
    Simulate, Trial, ApplyAndStart, FirstSwatch=300, QuickZone=400
};
struct Control {Rect r;Action action;};
struct DeskState {
    Settings setup;
    Book book;
    bool operator==(const DeskState&) const = default;
};
struct SelectionState : DeskState {
    // -1 means zones. A physical layer and zone selection are mutually exclusive.
    int layer=-1;
    bool front=false;
    std::string surfaceId;
    std::vector<unsigned> selection;
};
struct Drag {
    unsigned zone=0;
    int handle=Outside;
    Rect initial{},candidate{};
    Point start{};
    Problem problem=Problem::Ok;
    bool moved=false;
};
class Draft : public SelectionState {
    std::vector<SelectionState> past_,future_;
    void commit(SelectionState old);
    void replace(SelectionState);
    Screens screens_;
    std::optional<Editor> moving_;
    std::optional<SelectionState> priorPhysical_;
    int drawLayer_=-1;
    void syncDesk();
    static int physicalHandle(Rect,Point,Point);
    int physicalTarget(Point p,Point tol) const;
    Point relative(Point p) const;
    void startPhysical(Point p,Point tol,int layer);
    void changePhysical(Action,bool fast);
public:
    Desk desk;
    bool drawing=false,full=false;
    std::optional<Drag> drag;
    std::wstring hint;
    int tab=0;
    Action hovered=Action::Nil;
    Rect map{};
    std::vector<Control> controls;
    bool hasUndoApplied=false,confirmed=false,wasActive=false;
    bool canStart() const {return confirmed && liveKeys==setup.prefs.keys;}
    Action primary() const {return canStart() && !wasActive ? Action::ApplyAndStart : Action::Apply;}
    size_t appIndex=0;
    std::string extraId;
    unsigned photoMask=0;
    const Screen* extraScreen() const;
    Dock currentDock() const;
    void setDock(Dock);
    void editVersion(Action,std::wstring name={},size_t index=0);
    void detect(const std::vector<Rect>& frames);
    std::optional<Preview> preview;
    Shortcuts liveKeys{};
    explicit Draft(Settings settings,Screens screens,Book profiles);
    const Screens& monitors() const noexcept {return screens_;}
    bool isPhysical() const noexcept {return layer>=0 && !front;}
    bool isDragging() const noexcept {return moving_.has_value() || drag.has_value();}
    bool isDrawing() const noexcept {return drawing || drawLayer_>=0;}
    bool drawingBlock() const noexcept {return drawLayer_>=Extra;}
    bool drawingNotebook() const noexcept {return drawLayer_==Notebook;}
    Issue validity() const {return issue(setup,screens_);}
    size_t conflicts() const;
    void selectPhysical(int index);
    void cycleAll(int dir);
    void changeDesk(DeskState next);
    void setSetup(Settings next);
    void chooseMonitor(bool rear,size_t index);
    void chooseApp(std::wstring filename);
    void previewStart(Point desktop);
    void previewDrag(Point desktop);
    void cancelPreview() {preview.reset();}
    void adjustPhysical(int handle,int dx,int dy);
    Profile& profile(){return book.profile();}
    const Profile& profile() const{return book.profile();}
    const Surface& surface() const {return desk.get(front,surfaceId);}
    unsigned id() const {return selection.empty()?0:selection.front();}
    const Zone* selected() const {return lookup(profile(),id());}
    Zone* selected(){return lookup(profile(),id());}
    bool contains(unsigned id) const;
    std::vector<unsigned> shown() const;
    bool canUndo()const {return !past_.empty();}
    bool canRedo()const {return !future_.empty();}
    Action button(Point panelPoint) const;
    void undo();
    void redo();
    void change(Book next);
    void pick(unsigned key,bool extend=false);
    void cycle(int dir);
    void jump(unsigned profileIndex);
    void choose(Preset preset);
    void rename(std::wstring title,bool profileName);
    void recolor(unsigned color);
    void anchor(Anchor a);
    void action(Action kind,bool fast=false);
    int handleAt(Point p,Point tol) const;
    void begin(Point desktop,Point tolerance,bool multi);
    void track(Point desktop,bool free=false);
    void finish(bool commit=true);
    void nudge(int x,int y,bool resize);
    void cancelGesture();
    void setProblem(Problem);
};
constexpr unsigned swatches[]={0xf09bc9,0x80d7b5,0x8dbef6,0xe9ad71,0xb6a1ff,0x6cd8e0,0xff8f88,0x95c778};
void paintStudio(Gdiplus::Graphics&,Draft&,double scale);
void paintCanvas(Gdiplus::Graphics&,Draft&,int w,int h);
std::wstring numberChord(unsigned mods);
class Studio : public std::enable_shared_from_this<Studio> {
    HWND owner_{},panel_{},overlay_{},capture_{};
    ULONG_PTR token_{};
    double scale_=1.;
    Action pressed_=Action::Nil,posted_=Action::Nil;
    bool moving_=false,ending_=false;
    Point offset_{};
    Draft ui_;
    DeskState baseline_;
    std::optional<DeskState> undoApplied_;
    bool simDrag_=false;
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM) noexcept;
    LRESULT message(HWND,UINT,WPARAM,LPARAM);
    Point desktop(bool panel,Point p) const;
    void arrange(bool present);
    void draw(HWND);
    void refresh(bool all=true);
    void invoke(Action);
    void gesture(HWND,Point);
    void key(WPARAM);
    void command(Action);
    void profileFile(bool importing);
    void chooseAction(Action);
    void chooseApp();
public:
    Studio(HWND owner,Settings calibration,Screens screens,Book book,std::optional<DeskState> previous={});
    ~Studio();
    Studio(const Studio&)=delete;
    Studio& operator=(const Studio&)=delete;
    bool consume(Action action) noexcept {
        if(!ending_ || action==Action::Nil || posted_!=action)return false;
        posted_=Action::Nil;return true;
    }
    void open(bool present=true);
    void startPage(Action page,unsigned mask=0) {ui_.photoMask=mask;ui_.action(page);refresh();}
    void switchVersion(size_t index) {ui_.editVersion(Action::DeskMenu,{},index);arrange(true);}
    void focus();
    HWND panel() const {return panel_;}
    const Screens& screens() const {return ui_.monitors();}
    const Book& value() const {return ui_.book;}
    const Settings& calibration() const {return ui_.setup;}
    const DeskState& draft() const {return ui_;}
    void show(bool visible);
    void notice(bool verified,Shortcuts live,bool resume);
    void error(std::wstring msg);
};
} // namespace smb::zones
