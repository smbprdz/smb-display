#pragma once
#include "displays.hpp"
#include <filesystem>
#include <string_view>

namespace smb {
struct Chord {
    unsigned mods{},key{};
    bool operator==(const Chord&) const = default;
};
struct Shortcuts {
    Chord stop{7,0x79}; // Ctrl + Alt + Shift + F10
    Chord edit{3,0x77}; // Ctrl + Alt + F8
    bool operator==(const Shortcuts&) const = default;
};
enum class MacroKey : unsigned { Off, CtrlAltF9, CtrlAltP, F6, F14, Numpad0 };
struct CaptureKeys {
    bool print=true;
    MacroKey macro=MacroKey::CtrlAltF9;
    bool operator==(const CaptureKeys&) const=default;
};
Chord photoKey(MacroKey);
std::wstring photoLabel(MacroKey,bool window=false);
struct Preferences {
    bool magnets=true, labels=true, pauseFullScreen=false, rawEdges=true;
    std::vector<std::wstring> pauseApps;
    Shortcuts keys;
    CaptureKeys capture;
    bool operator==(const Preferences&) const = default;
};
// A single source of truth for painting, simulation and the physical cursor.
struct Placement {
    Rect notebook{.30,.45,.70,1.};
    std::vector<Rect> extra;
    Calibration geometry() const {return {notebook,notebook,notebook,false,extra};}
    bool operator==(const Placement&) const = default;
};
// Only a local display identifier is retained. An unplugged screen keeps
// its choice but is never part of the compiled cursor geometry.
enum class Band : unsigned { All, First, Middle, Last };
struct Dock {
    std::string id;
    bool front=false;
    Edge edge=Edge::None; // explicitly keep native Windows navigation
    Band band=Band::All;
    bool operator==(const Dock&) const = default;
};
constexpr size_t maxDocks=32;
struct Settings {
    std::string signature,front,rear;
    Placement physical;
    Tuning tuning;
    Preferences prefs;
    std::vector<Dock> docks;
    bool operator==(const Settings&) const = default;
};
Settings defaults(const Screens&);
std::string pairKey(const Settings&,const Screens&);
const Dock* dockFor(const Settings&,std::string_view id);
bool knownExtras(const Settings&,const Screens&);
bool suggestDocks(Settings&,const Screens&);
bool connectScreen(Settings&,const Screens&,Dock);
bool matches(const Settings&,const Screens&);
Layout compile(const Settings&,const Screens&);
Issue issue(const Settings&,const Screens&);
bool validKey(Chord);
bool appName(std::wstring_view);
std::wstring chordName(Chord);
std::string encode(const Settings&);
Settings decode(std::string_view);
enum class Source { Primary, Backup, Missing, Invalid, Mismatch };
struct Loaded {
    Settings value;
    Source source;
};
Loaded load(const std::filesystem::path&,const Screens&);
void writeDocument(const std::filesystem::path&,std::string_view);
void save(const std::filesystem::path&,const Settings&,const Screens&);
} // namespace smb
