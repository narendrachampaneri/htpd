// HTPD - reads a converted document back: the single file and the bundle folder of docs/FORMAT.md.
//
// It gives the same sections and the same pieces of text as the reader in Python (reader/htpd_reader/bundle.py). A file
// that breaks the format is read as far as possible: a wrong line is text, or it is left out, but it is never a crash.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/types.hpp"

namespace htpd {

// A paragraph, the rows of a table or a listing: the exact text.
struct BundleBlock {
    enum class Kind : std::uint8_t { Paragraph, Table, Code } kind = Kind::Paragraph;
    std::string text;
    int page = 0;   // from 1; 0 when no page mark stands above it
};

struct BundleSection {
    std::string id;       // "sections/0011-3-1-thermal-derating"
    std::string title;
    std::string number;   // "3.1", or ""
    int page_start = 0, page_end = 0, span_page_end = 0;   // span_page_end: with all its subsections
    int parent = -1;      // index of the section above it, or -1. Never a section below it
    std::vector<int> ocr_pages;   // the pages whose text was read by OCR
    std::vector<BundleBlock> blocks;   // its own text. Figures are left out: their captions stand in the text as well
};

struct Bundle {
    std::string source_file;   // "manual.pdf"
    std::string title;
    int pages = 0;
    std::vector<BundleSection> sections;   // in the order of the document

    std::size_t depth(std::size_t section) const;   // 0 = a section at the top
};

// How a single file starts.
inline constexpr std::string_view kSingleFileStart = "---\nhtpd_file: ";

// The content of a single file. `name`: what the document is called when the file does not say it.
Result<Bundle> read_single_file(std::string_view content, std::string_view name);
Result<Bundle> read_bundle_folder(const std::filesystem::path& folder);

// The whole file, or why it cannot be read.
Result<std::string> read_file_bytes(const std::filesystem::path& file);

}  // namespace htpd
