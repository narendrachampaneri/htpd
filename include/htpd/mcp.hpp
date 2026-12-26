// HTPD - `htpd mcp`: the passages of documents for AI programs. A small server of the Model Context Protocol: one JSON
// message per line comes in on the standard input, the answers go out on the standard output. Three tools: ask, contents
// and read. Their descriptions are short, because every AI pays for them in every chat.
#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "htpd/ask.hpp"
#include "htpd/json.hpp"

namespace htpd {

class McpServer {
public:
    struct Options {
        std::filesystem::path root;   // where relative paths start; empty: the folder the program runs in
        OpenOptions open;
        unsigned threads = 0;
    };
    McpServer(const SearchNetwork* network, Options options) : network_(network), options_(std::move(options)) {}

    // The answer to one line, or nothing when it needs none.
    std::optional<std::string> answer(std::string_view line);

private:
    struct Opened {
        std::filesystem::path path;
        std::filesystem::file_time_type changed;
        std::uintmax_t bytes = 0;
        std::unique_ptr<Search> search;
    };

    std::optional<std::string> handle(const json::Value& message);
    std::string call(const json::Value* params);              // the result of a tool
    Result<std::string> ask(const json::Value& arguments);
    Result<std::string> contents(const json::Value& arguments);
    Result<std::string> documents() const;                    // the PDFs and HTPD files of the folder where relative paths start
    Result<std::string> read(const json::Value& arguments);
    Result<const Search*> document(const json::Value& arguments);

    const SearchNetwork* network_;
    Options options_;
    std::list<Opened> opened_;   // the documents used last, the newest first
};

// The command `htpd mcp`: its arguments without "mcp". Returns the exit code.
int run_mcp(std::span<const std::string_view> arguments, std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace htpd
