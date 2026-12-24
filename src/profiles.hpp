#pragma once
#include "config.hpp"
#include "zones.hpp"
namespace smb::zones {
constexpr size_t maxProfiles=16,maxRules=64,maxName=40;
constexpr size_t maxDesks=16;
struct Profiles {
    std::vector<Profile> layouts;
    unsigned active=0;
    bool resume=true, hotkeys=true;
    unsigned modifiers=7; // Ctrl + Alt + Shift
    Profile& profile() {return layouts.at(active);}
    const Profile& profile() const {return layouts.at(active);}
    bool operator==(const Profiles&) const=default;
};
// The active version lives in the existing two documents. Park only the
// other versions here so zone edits cannot update a stale duplicate.
struct DeskVersion {
    std::wstring name;
    Settings setup;
    Profiles profiles;
    bool operator==(const DeskVersion&) const=default;
};
struct Book : Profiles {
    std::wstring deskName=L"Principal";
    std::vector<DeskVersion> others;
    bool operator==(const Book&) const=default;
};
struct ReadBook {Book book; Source source=Source::Missing;};
void populateExtras(Desk&,const Settings&,const Screens&);
Desk workspace(const Settings& settings,const Screens& screens);
Book starter(const Desk&);
Book examples(const Desk&);
std::filesystem::path bookFile(const std::filesystem::path& calibration,std::string_view signature);
bool validName(std::wstring_view name);
bool validProfile(const Profile&);
bool uniqueName(const Profiles&,const std::wstring&,int except=-1);
std::wstring freshName(const Book&,std::wstring stem);
bool newProfile(Book&,std::wstring name,bool copy);
bool deleteProfile(Book&);
bool availableName(const Book&,const std::wstring&);
std::wstring freshDesk(const Book&,std::wstring stem);
bool copyDesk(Book&,const Settings&,std::wstring name);
bool switchDesk(Book&,Settings&,const Screens&,size_t index,bool discard=false);
std::string serialize(const Book&);
Book parseBook(std::string_view);
ReadBook readBook(const std::filesystem::path&,const Desk&);
void saveBook(const std::filesystem::path&,const Book&);
void saveDesk(const std::filesystem::path& file,const Settings& settings,const Screens& screens,const Book& book);
bool recoverDesk(const std::filesystem::path& file) noexcept;
Profile importProfile(const std::filesystem::path&);
void exportProfile(const std::filesystem::path&,const Profile&);
bool remember(Profile&,const std::wstring& process,unsigned id);
unsigned remembered(const Profile&,const std::wstring& process);
} // namespace smb::zones
