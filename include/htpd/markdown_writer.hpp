// HTPD - the Markdown form: the whole document as ONE lean Markdown file.
//
// It is made to be uploaded to an AI chat, where every token is paid for: the
// text of the document with its own headings, a short mark where each page
// starts, tables as Markdown tables, lists and code - and nothing else. It is
// the same document model as in the other two forms, only written differently.
// docs/FORMAT.md section 12 describes the form.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/bundle_writer.hpp"
#include "htpd/types.hpp"

namespace htpd {

// Writes `file` ("manual.md"), and the pictures of the figures as F1.png, F2.png, ... into the folder
// "manual_figures" beside it when the document has any. A file that is not such a Markdown file is never replaced,
// one that is only with `force`; the pictures of the conversion before are replaced with it.
Result<WriteReport> write_markdown_file(const std::filesystem::path& file, const std::vector<Section>& sections,
                                        const BundleInfo& info, const WriteOptions& options = {});

// ---- building blocks, exposed for testing --------------------------------

// The text of the file. `figures` is the folder of the pictures as the text names it ("manual_figures").
std::string markdown_text(const std::vector<Section>& sections, const BundleInfo& info, std::string_view figures);

}  // namespace htpd
