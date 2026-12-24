// HTPD - a small JSON reader and writer (RFC 8259), for the head of the search network's file, the section lines of a
// single file and the messages of `htpd mcp`. The reader is strict: what is not JSON is an error, never a guess.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/types.hpp"

namespace htpd::json {

struct Value {
    enum class Kind : std::uint8_t { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    bool flag = false;
    std::string text;                                     // of a string; of a number: as it was written
    std::vector<Value> items;                             // of an array; of an object: the values of its members
    std::vector<std::string> names;                       // of an object: the name of each item

    bool is(Kind k) const { return kind == k; }
    // The member with this name (the last one, when it stands there twice), or nullptr: also when this is no object.
    const Value* find(std::string_view name) const;
    std::optional<double> number() const;                 // empty when it is no number
    std::optional<std::int64_t> integer() const;          // empty when it is no whole number
};

inline constexpr int kMostDepth = 64;   // arrays and objects inside each other

Result<Value> parse(std::string_view text);

std::string quote(std::string_view s);   // "..." with everything escaped that must be; a wrong byte becomes U+FFFD
std::string write(const Value& value);

}  // namespace htpd::json
