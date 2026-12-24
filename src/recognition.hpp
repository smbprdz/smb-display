#pragma once
#include "profiles.hpp"

namespace smb::zones {
// Input is a front-to-back list of visible frames, with no window identity,
// titles, content or screenshots. Only ordinary zones survive confirmation.
std::vector<Rect> openFrames();
struct Recognition {
    unsigned rear{},front{},extras{},skipped{};
    bool inferred=false;
    unsigned count() const {return rear+front+extras;}
    std::wstring summary() const;
};
// Changes are made to a new, independent version in the caller's draft only.
Recognition recognize(Settings&,Book&,const Screens&,const std::vector<Rect>&);
} // namespace smb::zones
