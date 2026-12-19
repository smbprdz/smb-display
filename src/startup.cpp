#include "startup.hpp"
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <winrt/base.h>
#include <iterator>
#include <memory>
#include <stdexcept>

namespace smb {
namespace fs=std::filesystem;
namespace {
constexpr auto marker=L"SMB Display | SIMBAproduz";
constexpr std::wstring_view prefix=L"--iniciar=";
bool valid(std::string_view s) {
    return s.size()==16 && s.find_first_not_of("0123456789abcdef")==s.npos;
}
winrt::com_ptr<IShellLinkW> shellLink() {
    winrt::com_ptr<IShellLinkW> item;
    winrt::check_hresult(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,
                                         IID_IShellLinkW,item.put_void()));
    return item;
}
}
fs::path executablePath() {
    std::wstring name(32768,0);
    auto n=GetModuleFileNameW(nullptr,name.data(),DWORD(name.size()));
    if(!n || n>=name.size()) throw std::runtime_error("Executable path");
    name.resize(n);
    return name;
}
fs::path startupPath() {
    PWSTR folder=nullptr;
    winrt::check_hresult(SHGetKnownFolderPath(FOLDERID_Startup,KF_FLAG_DEFAULT,nullptr,&folder));
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> release(folder,CoTaskMemFree);
    return fs::path(folder)/L"SMB Display.lnk";
}
std::wstring startArgument(const Registration& r) {
    if(r.mode==StartupMode::Tray && r.signature.empty()) return L"--suspenso";
    if(r.mode!=StartupMode::Automatic || !valid(r.signature)) return {};
    return std::wstring(prefix)+std::wstring(r.signature.begin(),r.signature.end());
}
std::optional<std::string> startSignature(std::wstring_view arg) {
    if(!arg.starts_with(prefix)) return {};
    auto id=arg.substr(prefix.size());
    if(id.size()!=16 || id.find_first_not_of(L"0123456789abcdef")!=id.npos) return {};
    std::string result;
    result.reserve(id.size());
    for(auto ch:id) result.push_back(static_cast<char>(ch));
    return result;
}
StartupLink::StartupLink(fs::path exe,fs::path link):exe_(std::move(exe)),path_(std::move(link)) {}
StartupLink userStartup() {return StartupLink(executablePath(),startupPath());}
Registration StartupLink::inspect(const fs::path& p) const {
    const Registration foreign{StartupMode::Foreign,{}};
    auto attr=GetFileAttributesW(p.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES) return GetLastError()==ERROR_FILE_NOT_FOUND?Registration{}:foreign;
    if(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) return foreign;
    auto link=shellLink();
    winrt::check_hresult(link.as<IPersistFile>()->Load(p.c_str(),STGM_READ));
    wchar_t name[128]{},args[128]{},target[2048]{};
    if(link->GetDescription(name,int(std::size(name)))!=S_OK || wcscmp(name,marker) ||
       link->GetPath(target,int(std::size(target)),nullptr,SLGP_RAWPATH)!=S_OK ||
       _wcsicmp(target,exe_.c_str()) ||
       link->GetArguments(args,int(std::size(args)))!=S_OK) return foreign;
    if(!wcscmp(args,L"--suspenso")) return {StartupMode::Tray,{}};
    if(auto token=startSignature(args)) return {StartupMode::Automatic,*token};
    return foreign;
}
Registration StartupLink::read() const noexcept {
    try { return inspect(path_); } catch(...) {return {StartupMode::Foreign,{}};}
}
bool StartupLink::write(const Registration& desired) const noexcept {
    try {
        const auto old=read();
        if(old.mode==StartupMode::Foreign || desired.mode==StartupMode::Foreign) return false;
        if(old==desired) return true;
        if(desired.mode==StartupMode::Off)
            return desired.signature.empty() && read()==old && DeleteFileW(path_.c_str())!=FALSE;
        auto args=startArgument(desired);
        if(args.empty() || !fs::is_regular_file(exe_) || !fs::is_directory(path_.parent_path())) return false;
        auto link=shellLink();
        winrt::check_hresult(link->SetPath(exe_.c_str()));
        winrt::check_hresult(link->SetWorkingDirectory(exe_.parent_path().c_str()));
        winrt::check_hresult(link->SetArguments(args.c_str()));
        winrt::check_hresult(link->SetDescription(marker));
        winrt::check_hresult(link->SetIconLocation(exe_.c_str(),0));
        winrt::check_hresult(link->SetShowCmd(SW_SHOWNORMAL));
        auto tmp=path_.parent_path()/(L"SMB-Display-"+std::to_wstring(GetCurrentProcessId())+
                                    L"-"+std::to_wstring(GetTickCount64())+L".tmp");
        HANDLE reserved=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(reserved==INVALID_HANDLE_VALUE) return false;
        CloseHandle(reserved);
        struct Cleanup {
            const fs::path& p;
            ~Cleanup(){ DeleteFileW(p.c_str()); }
        } cleanup{tmp};
        winrt::check_hresult(link.as<IPersistFile>()->Save(tmp.c_str(),TRUE));
        if(inspect(tmp)!=desired || read()!=old) return false;
        DWORD flags=MOVEFILE_WRITE_THROUGH;
        if(old.mode!=StartupMode::Off) flags|=MOVEFILE_REPLACE_EXISTING;
        return MoveFileExW(tmp.c_str(),path_.c_str(),flags) && read()==desired;
    } catch(...) {return false;}
}
bool Resident::allowed(const Registration& link,const Loaded& saved,const Screens& screens) const {
    return available() && valid(expected) && link.mode==StartupMode::Automatic &&
           link.signature==expected && saved.source==Source::Primary &&
           saved.value.signature==expected && issue(saved.value,screens)==Issue::Ok;
}
} // namespace smb
