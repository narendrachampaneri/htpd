// The command `htpd ask`: reads the arguments, answers the questions, writes the answers.
#include <unistd.h>   // isatty

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <future>
#include <istream>
#include <ostream>

#include "htpd/ask.hpp"
#include "htpd/cache.hpp"
#include "htpd/text.hpp"

namespace htpd {

namespace {

constexpr std::string_view kUsage = R"(htpd ask - the passages of a document that answer a question, with their pages

Usage:
  htpd ask <file> "question" ["question" ...] [options]
  htpd ask <file> [options] < questions.txt      One question per line

<file> is a PDF, an .htpd file or a bundle folder.

Options:
      --tokens <n>          At most this much text for each question, in words
                            and signs (default 1000)
      --json                The same as JSON, with scores
      --model <file>        Another search network than the one in the program
                            (also: the environment variable HTPD_MODEL), or
                            none: only the words are compared
      --no-cache            Do not keep the text of a PDF for the next question,
                            and do not use what was kept
      --password <text>     Password of an encrypted PDF (its text is not kept)
      --ocr <auto|on|off>   Text in pictures and scanned pages, as for convert
      --ocr-lang <langs>    Tesseract language(s), e.g. eng+deu (default eng)

Options for tuning (docs/ASK.md):
      --words <n>           Candidates from the word search (default 100)
      --meaning <n>         Candidates from the finder (default 100)
      --read <n>            So many of these, the best ones, are read by the
                            network (0: all; default: as its file says)
      --gap <x>             Leave out passages that score this much less than
                            the best one
      --threads <n>         Processors to use (default: all, at most 8)
      --times               Say on the error output where the time went
)";

template <class T>
bool parse_number(std::string_view s, T least, T most, T& out) {
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    return ec == std::errc{} && end == s.data() + s.size() && out >= least && out <= most;
}

}  // namespace

int run_ask(std::span<const std::string_view> args, std::istream& in, std::ostream& out, std::ostream& err) {
    OpenOptions open;
    open.cache = TextCache::usual_folder();
    AskSettings settings;
    std::string file, model;
    std::vector<std::string> questions;
    bool as_json = false, no_more_options = false, times = false;
    unsigned threads = 0;

    const auto usage_error = [&](std::string_view message) {
        err << "htpd: " << message << "\nTry 'htpd ask --help'.\n";
        return 2;
    };
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (no_more_options || !arg.starts_with('-') || arg.size() < 2) {
            if (file.empty()) file = arg;
            else questions.emplace_back(arg);
            continue;
        }
        if (arg == "--") {
            no_more_options = true;
            continue;
        }
        if (arg == "--help" || arg == "-h") {
            out << kUsage;
            return 0;
        }
        if (arg == "--json") {
            as_json = true;
            continue;
        }
        if (arg == "--no-cache") {
            open.cache.clear();
            continue;
        }
        if (arg == "--times") {
            times = true;
            continue;
        }
        if (i + 1 == args.size()) return usage_error(std::format("unknown option '{}', or its value is missing", arg));
        const std::string_view v = args[++i];
        if (arg == "--tokens") {
            if (!parse_number<std::size_t>(v, 1, 1'000'000, settings.tokens)) return usage_error("--tokens must be a number from 1 to 1000000");
        } else if (arg == "--words") {
            if (!parse_number<std::size_t>(v, 0, 10'000, settings.by_words)) return usage_error("--words must be a number from 0 to 10000");
        } else if (arg == "--meaning") {
            if (!parse_number<std::size_t>(v, 0, 10'000, settings.by_meaning)) return usage_error("--meaning must be a number from 0 to 10000");
        } else if (arg == "--read") {
            if (!parse_number<std::size_t>(v, 0, 20'000, settings.read.emplace())) return usage_error("--read must be a number from 0 to 20000");
        } else if (arg == "--gap") {
            if (!parse_number<float>(v, 0, 1e6, settings.gap.emplace())) return usage_error("--gap must be a number from 0 up");
        } else if (arg == "--threads") {
            if (!parse_number<unsigned>(v, 1, 64, threads)) return usage_error("--threads must be a number from 1 to 64");
        } else if (arg == "--model") {
            model = v;
        } else if (arg == "--password") {
            open.password = v;
        } else if (arg == "--ocr") {
            if (v != "auto" && v != "on" && v != "off") return usage_error("--ocr must be auto, on or off");
            open.ocr = v == "on" ? OcrMode::On : v == "off" ? OcrMode::Off : OcrMode::Auto;
        } else if (arg == "--ocr-lang") {
            if (v.empty() || v.find_first_not_of("abcdefghijklmnopqrstuvwxyz_+") != std::string_view::npos) {
                return usage_error("--ocr-lang needs Tesseract language names such as eng or eng+deu");
            }
            open.ocr_options.language = v;
        } else {
            return usage_error(std::format("unknown option '{}'", arg));
        }
    }
    if (file.empty()) return usage_error("no file given");
    if (questions.empty()) {
        for (std::string line; std::getline(in, line);) {
            if (line.ends_with('\r')) line.pop_back();
            if (line.find_first_not_of(" \t") != std::string::npos) questions.push_back(line);
        }
        if (questions.empty()) return usage_error("no question given");
    }
    for (std::string& q : questions) {
        q = text::sanitize_utf8(q);
        if (const std::string wrong = wrong_question(q); !wrong.empty()) return usage_error(wrong);
    }

    std::string took;
    auto last = std::chrono::steady_clock::now();
    const auto lap = [&](std::string_view what) {
        const auto now = std::chrono::steady_clock::now();
        took += std::format("{}{} {:.1f} ms", took.empty() ? "" : ", ", what, std::chrono::duration<double, std::milli>(now - last).count());
        last = now;
    };
    // The network gets ready while the document is opened. What is wrong with a file that was named is said at once.
    std::unique_ptr<SearchNetwork> network;
    std::string wrong_network;
    auto getting = std::async(std::launch::async, [&] {
        if (auto found = find_network(model)) network = std::move(*found);
        else wrong_network = found.error().message;
    });
    const auto network_fails = [&] {
        if (getting.valid()) getting.get();
        if (wrong_network.empty()) return false;
        err << "htpd: " << wrong_network << '\n';
        return true;
    };
    const bool named = !network_named(model).empty();
    if (named && network_fails()) return 1;

    if (isatty(STDERR_FILENO) != 0) {
        open.on_progress = [](int done, int total) {
            if (done % 25 == 0 || done == total) std::fprintf(stderr, "\r  reading page %d of %d%s", done, total, done == total ? "\n" : "");
        };
    }
    auto bundle = open_document(file, open);
    if (!bundle) {
        err << "htpd: " << bundle.error().message << '\n';
        return 1;
    }
    lap("document");
    if (network_fails()) return 1;
    if (network == nullptr && !named) err << "htpd: this program was built without a search network (docs/ASK.md): only the words are compared\n";
    lap("network");
    const Search search(std::move(*bundle), network.get(), threads);
    lap(std::format("{} passages", search.passages().size()));
    if (search.passages().empty()) {
        err << std::format("htpd: '{}' has no text\n", file);
        return 1;
    }
    std::vector<Answer> answers;
    for (const std::string& q : questions) answers.push_back(search.ask(q, settings));
    lap(std::format("{} question{}", questions.size(), questions.size() == 1 ? "" : "s"));
    if (times) err << "htpd: " << took << '\n';
    out << (as_json ? answers_as_json(search.bundle(), answers) : answers_as_text(search.bundle(), answers));
    return 0;
}

}  // namespace htpd
