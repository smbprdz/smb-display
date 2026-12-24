#pragma once
#include "geometry.hpp"
#include <string>
#include <vector>

namespace smb {
struct Screen {
    std::string id;
    std::wstring device, name;
    Rect area, work;
    unsigned dpi=96;
    bool primary=false;
    unsigned rotation=0;
    unsigned signalWidth=0, signalHeight=0;
    double hz=0;
};
using Screens=std::vector<Screen>;
Screens discover();
const Screen* findScreen(const Screens&,const std::string& id);
std::string fingerprint(const Screens&);
bool sameWorkspace(const Screens& saved,const Screens& current);
std::wstring describe(const Screens&);
} // namespace smb
