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
struct Preferences {
    bool magnets=true, labels=true, pauseFullScreen=true, rawEdges=true;
    std::vector<std::wstring> pauseApps;
    Shortcuts keys;
    bool operator==(const Preferences&) const = default;
};
// A single source of truth for painting, simulation and the physical cursor.
struct Placement {
    Rect notebook{.30,.45,.70,1.};
    std::vector<Rect> extra;
    Calibration geometry() const {return {notebook,notebook,notebook,false,extra};}
    bool operator==(const Placement&) const = default;
};
struct Settings {
    std::string signature,front,rear;
    Placement physical;
    Tuning tuning;
    Preferences prefs;
    bool operator==(const Settings&) const = default;
};
Settings defaults(const Screens&);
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
