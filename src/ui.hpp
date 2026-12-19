#pragma once
#include "editor.hpp"
#include "zones.hpp"
#include <memory>
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

namespace smb {
constexpr int panelWidth=1120,panelHeight=744;
std::wstring issueText(Issue issue);
Rect fitMap(Rect view,Rect display);
} // namespace smb
