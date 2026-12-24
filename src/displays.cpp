#include "displays.hpp"
#include <windows.h>
#include <shellscalingapi.h>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace smb {
namespace {
Rect bounds(RECT r) noexcept { return {double(r.left),double(r.top),double(r.right),double(r.bottom)}; }
// Stable local handle. Do not keep a hardware serial or a device path in the JSON.
std::string digest(std::wstring_view input) {
    unsigned long long h=14695981039346656037ULL;
    for (auto ch:input) {h^=static_cast<unsigned>(ch);h*=1099511628211ULL;}
    std::ostringstream result;
    result<<std::hex<<std::setw(16)<<std::setfill('0')<<h;
    return result.str();
}
BOOL CALLBACK observe(HMONITOR h,HDC,LPRECT,LPARAM param) noexcept {
    try {
        MONITORINFOEXW m{};m.cbSize=sizeof(m);
        if(!GetMonitorInfoW(h,&m)) return FALSE;
        UINT x=0,y=0;
        if (FAILED(GetDpiForMonitor(h,MDT_EFFECTIVE_DPI,&x,&y))) return FALSE;
        Screen s;
        s.device=m.szDevice;s.area=bounds(m.rcMonitor);s.work=bounds(m.rcWork);
        s.primary=(m.dwFlags&MONITORINFOF_PRIMARY)!=0;s.dpi=x;
        reinterpret_cast<Screens*>(param)->push_back(std::move(s));
        return TRUE;
    } catch(...) { return FALSE; }
}
template<class T,class Info>
T query(DISPLAYCONFIG_DEVICE_INFO_TYPE type,const Info& a) {
    T result{};
    result.header={type,sizeof(T),a.adapterId,a.id};
    if (DisplayConfigGetDeviceInfo(&result.header)!=ERROR_SUCCESS)
        throw std::runtime_error("DisplayConfigGetDeviceInfo");
    return result;
}
} // namespace

Screens discover() {
    Screens monitors;
    if (!EnumDisplayMonitors(nullptr,nullptr,observe,reinterpret_cast<LPARAM>(&monitors)))
        throw std::runtime_error("EnumDisplayMonitors");
    const UINT32 flags=QDC_ONLY_ACTIVE_PATHS;
    UINT32 n{},m{};
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG status=ERROR_INSUFFICIENT_BUFFER;
    for(int retry=0;retry<3 && status==ERROR_INSUFFICIENT_BUFFER;++retry) {
        if (GetDisplayConfigBufferSizes(flags,&n,&m)!=ERROR_SUCCESS || n>128 || m>512)
            throw std::runtime_error("GetDisplayConfigBufferSizes");
        paths.resize(n);modes.resize(m);
        status=QueryDisplayConfig(flags,&n,paths.data(),&m,modes.data(),nullptr);
    }
    if (status!=ERROR_SUCCESS || n!=monitors.size()) throw std::runtime_error("Extended desktop required");
    for (UINT32 i=0;i<n;++i) {
        auto& path=paths[i];
        auto a=query<DISPLAYCONFIG_SOURCE_DEVICE_NAME>(DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,path.sourceInfo);
        auto b=query<DISPLAYCONFIG_TARGET_DEVICE_NAME>(DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,path.targetInfo);
        auto it=std::find_if(monitors.begin(),monitors.end(),[&](auto& screen){return screen.device==a.viewGdiDeviceName;});
        if (it==monitors.end() || !it->id.empty() || !*b.monitorDevicePath || !path.targetInfo.targetAvailable)
            throw std::runtime_error("Unknown or cloned target");
        it->id=digest(b.monitorDevicePath);
        it->name=b.monitorFriendlyDeviceName;
        if (it->name.empty()) it->name=it->primary?L"Tela principal":L"Monitor";
        it->rotation=90*(unsigned(path.targetInfo.rotation)-1);
        const auto src=path.sourceInfo.modeInfoIdx;
        if (src>=m || modes[src].infoType!=DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE)
            throw std::runtime_error("Invalid source");
        auto& mode=modes[src].sourceMode;
        if (mode.position.x!=it->area.l || mode.position.y!=it->area.t ||
            mode.width!=it->area.width() || mode.height!=it->area.height())
            throw std::runtime_error("Display change in progress");
        auto dst=path.targetInfo.modeInfoIdx;
        if (dst<m && modes[dst].infoType==DISPLAYCONFIG_MODE_INFO_TYPE_TARGET) {
            auto& sig=modes[dst].targetMode.targetVideoSignalInfo;
            it->signalWidth=sig.activeSize.cx;it->signalHeight=sig.activeSize.cy;
        }
        auto rate=path.targetInfo.refreshRate;
        if (rate.Denominator) it->hz=double(rate.Numerator)/rate.Denominator;
    }
    std::sort(monitors.begin(),monitors.end(),[](auto& a,auto& b){return a.id<b.id;});
    for(size_t i=0;i<monitors.size();++i) {
        if(monitors[i].id.empty() || (i && monitors[i].id==monitors[i-1].id)) throw std::runtime_error("Duplicate target");
    }
    return monitors;
}
const Screen* findScreen(const Screens& displays,const std::string& id) {
    for (const auto& s:displays) if (id==s.id) return &s;
    return nullptr;
}
// WM_DEVICECHANGE is broadcast for unrelated peripherals too. Only suspend
// for such a broadcast when the actual display inputs to the engine changed.
bool sameWorkspace(const Screens& saved,const Screens& current) {
    if(saved.empty() || saved.size()!=current.size() || fingerprint(saved)!=fingerprint(current))return false;
    for(auto& item:saved) {
        const auto* screen=findScreen(current,item.id);
        if(!screen || screen->work!=item.work || screen->area!=item.area)return false;
    }
    return true;
}
std::string fingerprint(const Screens& screens) {
    std::vector<std::wstring> rows;
    for (auto& s:screens) {
        std::wostringstream o; o.imbue(std::locale::classic());
        o<<s.id.c_str()<<std::fixed<<std::setprecision(0)
          <<L'/'<<s.area.l<<L'/'<<s.area.t<<L'/'<<s.area.r<<L'/'<<s.area.b
          <<L'/'<<s.dpi<<L'/'<<s.rotation<<L'/'<<s.primary
          <<L'/'<<s.signalWidth<<L'/'<<s.signalHeight;
        rows.push_back(o.str());
    }
    std::sort(rows.begin(),rows.end());
    std::wstring all;
    for(auto& r:rows) all+=r+L";";
    return digest(all);
}
std::wstring describe(const Screens& monitors) {
    std::wostringstream o;
    for(auto& s:monitors) {
        o<<s.name<<L"  "<<s.device<<(s.primary?L"  (principal)":L"")<<L"\n";
        o<<L"Desktop "<<int(s.area.width())<<L" × "<<int(s.area.height())
         <<L"  ("<<int(s.area.l)<<L", "<<int(s.area.t)<<L")"
         <<L"  |  "<<s.dpi<<L" dpi  |  "<<s.rotation<<L"°\n";
        o<<L"Sinal "<<s.signalWidth<<L" × "<<s.signalHeight<<L"  |  "
         <<std::fixed<<std::setprecision(2)<<s.hz<<L" Hz\n\n";
    }
    return o.str();
}
} // namespace smb
