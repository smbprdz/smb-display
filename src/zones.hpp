#pragma once
#include "geometry.hpp"
#include <optional>
#include <string>
#include <string_view>

namespace smb::zones {
constexpr unsigned limit=32;
constexpr double minWidth=80,minHeight=56;
enum class Anchor : unsigned {
    Relative, Fixed, Right, Bottom, LowerRight, LeftOf, Over, RightOf, AboveAll, Under, LeftLow, RightLow, Count
};
enum class Modifier : unsigned { Shift, Ctrl, Alt, None, Count };
enum class Preset : unsigned { Columns, Header, Halves, Thirds, Empty };
enum class Problem : unsigned { Ok, Outside, Hidden, Small, NoSpace, NoSelection, Locked, Full, Incompatible };
struct Surface {
    Rect display,work;
    std::vector<Rect> holes;
    bool clear(Rect r) const noexcept;
    bool covered(Point p) const noexcept;
    bool operator==(const Surface&) const = default;
};
struct Desk {
    std::array<Surface,2> displays;
    const Surface& get(bool front) const noexcept {return displays[front?1:0];}
    bool operator==(const Desk&) const = default;
};
struct Zone {
    unsigned id{};
    bool front=false,locked=false,aspect=false;
    std::wstring name;
    unsigned color=0xee87bf;
    Anchor anchor=Anchor::Relative;
    Rect unit;       // normalized within the selected anchor rectangle
    Rect pixels;     // local pixel offsets for fixed edges and manual mode
    bool operator==(const Zone&) const = default;
};
struct Rule {
    std::wstring app;
    unsigned zone{};
    bool operator==(const Rule&) const = default;
};
struct Profile {
    std::wstring name=L"Geral";
    std::vector<Zone> items;
    std::vector<Rule> rules;
    int gap=12, margin=8, opacity=55;
    Modifier modifier=Modifier::Shift;
    bool enabled=true, magnets=true, adapt=true, reflow=false;
    bool restore=true, maximize=false, remember=false;
    bool operator==(const Profile&) const = default;
};
struct Target {
    Rect area{},frame{};
    Problem problem=Problem::Ok;
    bool valid() const noexcept {return problem==Problem::Ok;}
};
struct Insets {double left{},top{},right{},bottom{};};
Rect shellFrame(Rect visible,Insets borders) noexcept;
Rect offset(Rect,Point) noexcept;
Rect pixels(Rect) noexcept;
Rect intersect(Rect,Rect) noexcept;
Rect united(Rect,Rect) noexcept;
bool usable(Rect) noexcept;
Rect reference(const Surface&,Anchor) noexcept;
Anchor preferred(const Surface&,Rect) noexcept;
void bind(Zone&,const Surface&,Rect,Anchor);
Target resolve(const Zone&,const Profile&,const Desk&) noexcept;
const Zone* lookup(const Profile&,unsigned id) noexcept;
Zone* lookup(Profile&,unsigned id) noexcept;
const Zone* at(const Profile&,const Desk&,Point,bool onlyUsable=true,unsigned skip=0) noexcept;
int problems(const Profile&,const Desk&) noexcept;
unsigned nextId(const Profile&) noexcept;
unsigned add(Profile&,const Desk&,bool front,Rect,Anchor,std::wstring name={},unsigned ink=0);
Problem split(Profile&,const Desk&,unsigned id,bool across,double fraction=.5);
Problem merge(Profile&,const Desk&,unsigned id,unsigned other);
Problem duplicate(Profile&,const Desk&,unsigned id,unsigned& created);
Problem distribute(Profile&,const Desk&,const std::vector<unsigned>& ids,bool across);
Problem remove(Profile&,unsigned id);
void preset(Profile&,const Desk&,bool front,Preset);
void changeAdaptation(Profile&,const Desk&,bool enabled);
Rect magnet(const Profile&,const Desk&,bool front,unsigned id,Rect candidate,int handle,double radius);
std::wstring_view problemText(Problem);
std::wstring_view anchorText(Anchor);
std::wstring_view modifierText(Modifier);
} // namespace smb::zones
