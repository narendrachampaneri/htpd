// HTPD - the cache of `htpd ask`: the text of the PDFs that were asked before, so that the next question does not wait
// for the conversion. Only the user can read it. It is never needed: a file that is missing, damaged or cannot be written
// only costs time.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace htpd {

class TextCache {
public:
    static constexpr std::uintmax_t kMostBytes = 500'000'000;   // of all files together; the ones not used for longest go first

    // $XDG_CACHE_HOME/htpd, else ~/.cache/htpd; on Windows %LOCALAPPDATA%\htpd. Empty when none of them is known.
    static std::filesystem::path usual_folder();

    explicit TextCache(std::filesystem::path folder, std::uintmax_t most = kMostBytes) : folder_(std::move(folder)), most_(most) {}

    struct Entry {
        std::string text;               // the single file (docs/FORMAT.md section 11), without pictures
        bool pictures_unread = false;   // it has pictures that OCR could read, but there was no OCR
    };
    // `key`: the SHA-256 of the PDF, and what else changes its text. The version of the program is added here.
    std::optional<Entry> find(const std::string& key) const;
    void store(const std::string& key, const Entry& entry) const;

    std::filesystem::path file(const std::string& key) const;

private:
    void make_room() const;

    std::filesystem::path folder_;
    std::uintmax_t most_;
};

}  // namespace htpd
