#include "profiles.hpp"
#include <charconv>
#include <fstream>
#include <stdexcept>

namespace smb::zones {
namespace {
namespace fs=std::filesystem;
constexpr size_t maxBook=2u*1024*1024,maxSettings=65536;
constexpr std::string_view magic="SMBDisplay.Desk/1\n";
void ensure(bool condition) {
    if(!condition)throw std::runtime_error("Desk save or recovery failed");
}
fs::path pending(fs::path file){file+=L".pending";return file;}
std::string contents(const fs::path& file,size_t maxLength) {
    if(!fs::exists(file))return {};
    ensure(fs::is_regular_file(file) && !fs::is_symlink(file));
    std::ifstream stream(file,std::ios::binary|std::ios::ate);
    ensure(stream.good());
    auto n=static_cast<std::streamoff>(stream.tellg());
    ensure(n>0 && n<=static_cast<std::streamoff>(maxLength));
    std::string bytes(size_t(n),'\0');
    stream.seekg(0);stream.read(bytes.data(),n);
    ensure(stream.good());return bytes;
}
std::string field(std::string_view value) {
    return std::to_string(value.size())+'\n'+std::string(value);
}
std::string_view take(std::string_view& input,size_t max) {
    size_t n{},end=input.find('\n');ensure(end!=input.npos && end>0 && end<12);
    auto result=std::from_chars(input.data(),input.data()+end,n);
    ensure(result.ec==std::errc{} && result.ptr==input.data()+end && n<=max);
    input.remove_prefix(end+1);ensure(input.size()>=n);
    auto v=input.substr(0,n);input.remove_prefix(n);return v;
}
} // namespace

// The two JSON documents keep their existing filenames. A short-lived local
// record allows the first write to be undone if the second fails or the process
// exits between writes. A newer external edit is never discarded on recovery.
bool recoverDesk(const fs::path& file) noexcept {
    try {
        const auto journal=pending(file);
        if(!fs::exists(journal))return true;
        auto payload=contents(journal,2*maxBook+maxSettings+256);
        std::string_view buffer=payload;
        ensure(buffer.starts_with(magic));buffer.remove_prefix(magic.size());
        auto nextSettings=take(buffer,maxSettings);
        auto previous=take(buffer,maxBook);
        auto desired=take(buffer,maxBook);
        ensure(buffer.empty());
        auto setup=decode(nextSettings);
        (void)parseBook(desired);
        auto zones=bookFile(file,setup.signature);
        auto current=contents(zones,maxBook);
        if(contents(file,maxSettings)!=nextSettings) {
            if(current==desired && current!=previous) {
                if(previous.empty())ensure(fs::remove(zones));
                else writeDocument(zones,previous);
            } else ensure(current==previous);
        } else ensure(current==desired);
        return fs::remove(journal);
    } catch(...) { return false; }
}

void saveDesk(const fs::path& file,const Settings& settings,const Screens& screens,const Book& book) {
    ensure(issue(settings,screens)==Issue::Ok);
    const auto desired=serialize(book),next=encode(settings);
    ensure(desired.size()<=maxBook && next.size()<=maxSettings);
    (void)parseBook(desired);
    ensure(issue(decode(next),screens)==Issue::Ok && recoverDesk(file));
    const auto zones=bookFile(file,settings.signature);
    const auto original=contents(file,maxSettings);
    const auto prior=contents(zones,maxBook);
    bool physicalChange=true,layoutChange=true;
    try{if(!original.empty())physicalChange=decode(original)!=settings;}catch(...){}
    try{if(!prior.empty())layoutChange=parseBook(prior)!=book;}catch(...){}
    if(!layoutChange) {
        if(physicalChange)save(file,settings,screens);
        return;
    }
    if(!physicalChange){saveBook(zones,book);return;}
    const auto journal=pending(file);
    writeDocument(journal,std::string(magic)+field(next)+field(prior)+field(desired));
    try {
        saveBook(zones,book);
        save(file,settings,screens);
    }catch(...) {
        (void)recoverDesk(file);
        throw;
    }
    // Both files were committed. A stale marker is safe to clear at next start.
    std::error_code ec;fs::remove(journal,ec);
}
} // namespace smb::zones
