#pragma once
#include "config.hpp"
#include <optional>

namespace smb {
// No registry writer. A single shortcut belongs to this executable and user.
enum class StartupMode { Off, Tray, Automatic, Foreign };
struct Registration {
    StartupMode mode=StartupMode::Off;
    std::string signature;
    bool promptForAdmin=false;
    bool operator==(const Registration&) const=default;
};
std::filesystem::path executablePath();
std::filesystem::path startupPath();
std::wstring startArgument(const Registration&);
std::optional<std::string> startSignature(std::wstring_view);
std::optional<Registration> startRegistration(std::wstring_view);
bool administrator() noexcept;
std::optional<unsigned long> replacementParent(std::wstring_view) noexcept;
class StartupLink {
    std::filesystem::path exe_, path_;
    Registration inspect(const std::filesystem::path&) const;
public:
    StartupLink(std::filesystem::path exe,std::filesystem::path link);
    Registration read() const noexcept;
    bool write(const Registration&) const noexcept;
};
StartupLink userStartup();

// Manual suspension is sticky for this run, even if a delayed display or
// unlock notification follows. Only a deliberate activation clears it.
struct Resident {
    std::string expected;
    bool paused=false, locked=false, sleeping=false, disconnected=false;
    bool requested() const noexcept {return !expected.empty() && !paused;}
    bool available() const noexcept {return requested() && !locked && !sleeping && !disconnected;}
    bool allowed(const Registration& link, const Loaded& saved, const Screens& screens) const;
};
} // namespace smb
