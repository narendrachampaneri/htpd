#include "htpd/json.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <ranges>

#include "htpd/text.hpp"
#include "htpd/unicode.hpp"

namespace htpd::json {

namespace {

constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }

class Reader {
public:
    explicit Reader(std::string_view text) : s_(text) {}

    Result<Value> document() {
        Value v;
        if (!value(v, 0)) return error();
        spaces();
        if (at_ != s_.size()) {
            wrong("text after the end of the value");
            return error();
        }
        return v;
    }

private:
    std::unexpected<Error> error() const { return fail(std::format("not JSON at byte {}: {}", at_, why_)); }
    bool wrong(std::string_view why) {
        if (why_.empty()) why_ = why;
        return false;
    }
    char peek() const { return at_ < s_.size() ? s_[at_] : '\0'; }
    void spaces() {
        while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_;
    }
    bool word(std::string_view w) {
        if (!s_.substr(at_).starts_with(w)) return wrong("a value was expected");
        at_ += w.size();
        return true;
    }

    bool value(Value& v, int depth) {
        spaces();
        switch (peek()) {
            case '{': return object(v, depth);
            case '[': return array(v, depth);
            case '"': v.kind = Value::Kind::String; return string(v.text);
            case 't': v.kind = Value::Kind::Bool; v.flag = true; return word("true");
            case 'f': v.kind = Value::Kind::Bool; return word("false");
            case 'n': return word("null");
            default: return number(v);
        }
    }

    bool object(Value& v, int depth) {
        v.kind = Value::Kind::Object;
        if (depth >= kMostDepth) return wrong("too deep");
        ++at_;
        spaces();
        if (peek() == '}') return ++at_, true;
        while (true) {
            spaces();
            if (peek() != '"') return wrong("a name was expected");
            auto& [name, member] = v.members.emplace_back();
            if (!string(name)) return false;
            spaces();
            if (peek() != ':') return wrong("':' was expected");
            ++at_;
            if (!value(member, depth + 1)) return false;
            spaces();
            const char c = peek();
            if (c != ',' && c != '}') return wrong("',' or '}' was expected");
            ++at_;
            if (c == '}') return true;
        }
    }

    bool array(Value& v, int depth) {
        v.kind = Value::Kind::Array;
        if (depth >= kMostDepth) return wrong("too deep");
        ++at_;
        spaces();
        if (peek() == ']') return ++at_, true;
        while (true) {
            if (!value(v.items.emplace_back(), depth + 1)) return false;
            spaces();
            const char c = peek();
            if (c != ',' && c != ']') return wrong("',' or ']' was expected");
            ++at_;
            if (c == ']') return true;
        }
    }

    bool number(Value& v) {
        const std::size_t from = at_;
        const auto digits = [&] {
            const std::size_t first = at_;
            while (is_digit(peek())) ++at_;
            return at_ > first;
        };
        if (peek() == '-') ++at_;
        const std::size_t whole = at_;
        if (!digits()) return wrong("a value was expected");
        if (s_[whole] == '0' && at_ - whole > 1) return wrong("a number that starts with 0");
        if (peek() == '.') {
            ++at_;
            if (!digits()) return wrong("a digit was expected");
        }
        if (peek() == 'e' || peek() == 'E') {
            ++at_;
            if (peek() == '+' || peek() == '-') ++at_;
            if (!digits()) return wrong("a digit was expected");
        }
        v.kind = Value::Kind::Number;
        v.text = s_.substr(from, at_ - from);
        return true;
    }

    bool four_digits(char32_t& c) {
        c = 0;
        if (s_.size() - at_ < 4) return wrong("four hex digits were expected");
        const auto [end, ec] = std::from_chars(s_.data() + at_, s_.data() + at_ + 4, reinterpret_cast<std::uint32_t&>(c), 16);
        if (ec != std::errc{} || end != s_.data() + at_ + 4) return wrong("four hex digits were expected");
        at_ += 4;
        return true;
    }

    bool string(std::string& out) {
        ++at_;
        while (true) {
            std::size_t end = at_;
            while (end < s_.size() && s_[end] != '"' && s_[end] != '\\' && static_cast<unsigned char>(s_[end]) >= 0x20) ++end;
            const std::string_view piece = s_.substr(at_, end - at_);
            if (!unicode::is_utf8(piece)) return wrong("a string that is not UTF-8");
            out += piece;
            at_ = end;
            const char c = peek();
            if (at_ >= s_.size()) return wrong("a string without an end");
            if (static_cast<unsigned char>(c) < 0x20) return wrong("a control character in a string");
            ++at_;
            if (c == '"') return true;
            const char e = peek();
            ++at_;
            switch (e) {
                case '"': case '\\': case '/': out += e; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    char32_t cp = 0, low = 0;
                    if (!four_digits(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xE000) {   // a character of two halves
                        if (cp >= 0xDC00 || !s_.substr(at_).starts_with("\\u")) return wrong("half a character");
                        at_ += 2;
                        if (!four_digits(low)) return false;
                        if (low < 0xDC00 || low >= 0xE000) return wrong("half a character");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    }
                    text::append_utf8(out, cp);
                    break;
                }
                default: --at_; return wrong("an unknown escape");
            }
        }
    }

    std::string_view s_;
    std::size_t at_ = 0;
    std::string why_;
};

}  // namespace

const Value* Value::find(std::string_view name) const {
    for (const auto& [key, member] : members | std::views::reverse) {
        if (key == name) return &member;
    }
    return nullptr;
}

std::optional<double> Value::number() const {
    double v = 0;
    if (kind != Kind::Number) return std::nullopt;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (ec != std::errc{} || end != text.data() + text.size() || !std::isfinite(v)) return std::nullopt;
    return v;
}

std::optional<std::int64_t> Value::integer() const {
    const std::optional<double> v = number();
    if (!v || std::abs(*v) > 9e15 || *v != std::floor(*v)) return std::nullopt;   // up to here every whole number is exact
    return static_cast<std::int64_t>(*v);
}

Result<Value> parse(std::string_view text) { return Reader(text).document(); }

std::string quote(std::string_view s) {
    std::string out = "\"";
    out.reserve(s.size() + 2);
    for (std::size_t i = 0; i < s.size();) {
        const char32_t c = text::decode_utf8(s, i);
        switch (c) {
            case U'"': out += "\\\""; break;
            case U'\\': out += "\\\\"; break;
            case U'\n': out += "\\n"; break;
            case U'\r': out += "\\r"; break;
            case U'\t': out += "\\t"; break;
            default:
                if (c < 0x20 || c == 0x7F) out += std::format("\\u{:04x}", static_cast<unsigned>(c));
                else text::append_utf8(out, c);
        }
    }
    return out + '"';
}

std::string write(const Value& v) {
    std::string out;
    switch (v.kind) {
        case Value::Kind::Null: return "null";
        case Value::Kind::Bool: return v.flag ? "true" : "false";
        case Value::Kind::Number: return v.text;
        case Value::Kind::String: return quote(v.text);
        case Value::Kind::Array:
            for (const Value& item : v.items) out += (out.empty() ? "" : ",") + write(item);
            return "[" + out + "]";
        case Value::Kind::Object:
            for (const auto& [name, member] : v.members) out += (out.empty() ? "" : ",") + quote(name) + ":" + write(member);
            return "{" + out + "}";
    }
    return "null";
}

}  // namespace htpd::json
