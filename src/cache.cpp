#include "htpd/cache.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <vector>

#if defined(_WIN32)
#include <process.h>
#define getpid _getpid
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "fast_hash.hpp"
#include "htpd/bundle_reader.hpp"
#include "htpd/types.hpp"

namespace htpd {

namespace fs = std::filesystem;

namespace {

// Raise it when the same version of the program converts a PDF in another way than before.
constexpr int kCacheVersion = 1;
constexpr std::string_view kEnd = ".text", kUnfinished = ".part";

std::string first_line(const TextCache::Entry& e) {
    return std::format("htpd cache {} {} {} {:016x}\n", kCacheVersion, e.pictures_unread ? 1 : 0, e.text.size(), fast_hash(e.text, e.pictures_unread ? 1 : 2));
}

// Writes a new file that only the user can read. False, and no file, when that is not possible.
bool write_private(const fs::path& file, std::string_view a, std::string_view b) {
#if defined(_WIN32)
    std::ofstream out(file, std::ios::binary | std::ios::trunc);   // the folder belongs to the user
    out << a << b;
    out.close();
    bool good = static_cast<bool>(out);
#else
    const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    bool good = true;
    for (std::string_view part : {a, b}) {
        while (good && !part.empty()) {
            const ssize_t n = ::write(fd, part.data(), part.size());
            if (n > 0) part.remove_prefix(static_cast<std::size_t>(n));
            else good = n < 0 && errno == EINTR;
        }
    }
    good = ::close(fd) == 0 && good;
#endif
    std::error_code ec;
    if (!good) fs::remove(file, ec);
    return good;
}

bool is_ours(const std::string& name) {   // 64 hex digits and "-": the folder may hold files of others
    return name.size() > 65 && name[64] == '-' && name.find_first_not_of("0123456789abcdef") == 64;
}

}  // namespace

fs::path TextCache::usual_folder() {
    const auto named = [](const char* name) {
        const char* const v = std::getenv(name);
        return v != nullptr && fs::path(v).is_absolute() ? fs::path(v) : fs::path();
    };
#if defined(_WIN32)
    if (const fs::path base = named("LOCALAPPDATA"); !base.empty()) return base / "htpd";
#else
    if (const fs::path base = named("XDG_CACHE_HOME"); !base.empty()) return base / "htpd";
    if (const fs::path base = named("HOME"); !base.empty()) return base / ".cache" / "htpd";
#endif
    return {};
}

fs::path TextCache::file(const std::string& key) const {
    const std::size_t digest = std::min<std::size_t>(64, key.size());
    return folder_ / std::format("{}-{}.{}{}{}", key.substr(0, digest), kVersion, kCacheVersion, key.substr(digest), kEnd);
}

std::optional<TextCache::Entry> TextCache::find(const std::string& key) const {
    const fs::path path = file(key);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::nullopt;
    auto bytes = read_file_bytes(path);
    if (!bytes) return std::nullopt;
    const std::size_t line = bytes->find('\n') + 1;   // 0 when there is none
    Entry entry;
    const std::string head = bytes->substr(0, line);
    entry.text = bytes->substr(line);
    entry.pictures_unread = head.starts_with(std::format("htpd cache {} 1 ", kCacheVersion));
    if (head != first_line(entry)) return std::nullopt;   // damaged, or not written to its end
    fs::last_write_time(path, fs::file_time_type::clock::now(), ec);   // used just now
    return entry;
}

void TextCache::store(const std::string& key, const Entry& entry) const {
    if (entry.text.size() > most_) return;
    std::error_code ec;
    if (folder_.has_parent_path()) fs::create_directories(folder_.parent_path(), ec);
    if (fs::create_directory(folder_, ec)) fs::permissions(folder_, fs::perms::owner_all, ec);
    // First under another name, then in one step: nobody ever finds half a file.
    static std::atomic<unsigned> counter{0};
    const fs::path path = file(key), unfinished = path.string() + std::format("-{}-{}{}", static_cast<long>(getpid()), counter.fetch_add(1), kUnfinished);
    if (!write_private(unfinished, first_line(entry), entry.text)) return;
    fs::rename(unfinished, path, ec);
    if (ec) fs::remove(unfinished, ec);
    make_room();
}

void TextCache::make_room() const {
    struct Kept {
        fs::file_time_type used;
        std::uintmax_t bytes;
        fs::path path;
    };
    std::vector<Kept> kept;
    std::uintmax_t all = 0;
    std::error_code ec;
    for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        std::error_code gone;
        const fs::file_time_type used = it->last_write_time(gone);
        const std::uintmax_t bytes = it->is_regular_file(gone) ? it->file_size(gone) : 0;
        if (gone || !is_ours(name)) continue;
        if (name.ends_with(kUnfinished)) {   // of a program that was stopped
            if (used + std::chrono::hours(24) < fs::file_time_type::clock::now()) fs::remove(it->path(), gone);
        } else if (name.ends_with(kEnd)) {
            kept.push_back({used, bytes, it->path()});
            all += bytes;
        }
    }
    std::ranges::sort(kept, {}, &Kept::used);
    for (std::size_t i = 0; all > most_ && i < kept.size(); ++i) {
        if (fs::remove(kept[i].path, ec)) all -= kept[i].bytes;
    }
}

}  // namespace htpd
