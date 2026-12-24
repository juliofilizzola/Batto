#include "batto/json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace batto::json {

const Value* Value::Find(std::string_view key) const {
    if (!IsObject()) return nullptr;
    for (const auto& [k, v] : std::get<Object>(data)) {
        if (k == key) return &v;
    }
    return nullptr;
}

namespace {

// UTF-16 surrogates, as JSON writes characters past U+FFFF.
constexpr unsigned kHighSurrogateFirst = 0xD800;
constexpr unsigned kHighSurrogateLast = 0xDBFF;
constexpr unsigned kLowSurrogateFirst = 0xDC00;
constexpr unsigned kLowSurrogateLast = 0xDFFF;
constexpr unsigned kSupplementaryFirst = 0x10000;
constexpr unsigned kReplacementChar = 0xFFFD;  // stands in for half a pair

class Parser {
public:
    explicit Parser(std::string_view text) : s_(text) {}

    std::optional<Value> ParseDocument() {
        auto v = ParseValue();
        SkipWs();
        if (!v || pos_ != s_.size()) return std::nullopt;
        return v;
    }

private:
    std::string_view s_;
    size_t pos_ = 0;
    int depth_ = 0;

    void SkipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
    }

    bool Consume(char c) {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == c) { ++pos_; return true; }
        return false;
    }

    bool Match(std::string_view word) {
        if (s_.substr(pos_, word.size()) == word) { pos_ += word.size(); return true; }
        return false;
    }

    std::optional<Value> ParseValue() {
        // Settings files are small; the depth limit only guards against hostile input.
        if (++depth_ > 64) return std::nullopt;
        SkipWs();
        std::optional<Value> result;
        if (pos_ >= s_.size()) {
            result = std::nullopt;
        } else if (s_[pos_] == '{') {
            result = ParseObject();
        } else if (s_[pos_] == '[') {
            result = ParseArray();
        } else if (s_[pos_] == '"') {
            if (auto str = ParseString()) result = Value{*str};
        } else if (Match("true")) {
            result = Value{true};
        } else if (Match("false")) {
            result = Value{false};
        } else if (Match("null")) {
            result = Value{nullptr};
        } else {
            result = ParseNumber();
        }
        --depth_;
        return result;
    }

    std::optional<Value> ParseObject() {
        ++pos_;  // '{'
        Object obj;
        if (Consume('}')) return Value{obj};
        while (true) {
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != '"') return std::nullopt;
            auto key = ParseString();
            if (!key || !Consume(':')) return std::nullopt;
            auto v = ParseValue();
            if (!v) return std::nullopt;
            obj.emplace_back(std::move(*key), std::move(*v));
            if (Consume('}')) return Value{obj};
            if (!Consume(',')) return std::nullopt;
        }
    }

    std::optional<Value> ParseArray() {
        ++pos_;  // '['
        Array arr;
        if (Consume(']')) return Value{arr};
        while (true) {
            auto v = ParseValue();
            if (!v) return std::nullopt;
            arr.push_back(std::move(*v));
            if (Consume(']')) return Value{arr};
            if (!Consume(',')) return std::nullopt;
        }
    }

    std::optional<std::string> ParseString() {
        ++pos_;  // opening quote
        std::string out;
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return out;
            if (c != '\\') { out.push_back(c); continue; }
            if (pos_ >= s_.size()) return std::nullopt;
            char e = s_[pos_++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'u': {
                    auto code = ReadHex4();
                    if (!code) return std::nullopt;
                    // Characters past U+FFFF come as a high and a low surrogate, each in its own \u escape.
                    if (*code >= kHighSurrogateFirst && *code <= kHighSurrogateLast &&
                        s_.substr(pos_, 2) == "\\u") {
                        const size_t afterHigh = pos_;
                        pos_ += 2;
                        auto low = ReadHex4();
                        if (!low) return std::nullopt;
                        if (*low >= kLowSurrogateFirst && *low <= kLowSurrogateLast) {
                            *code = kSupplementaryFirst + ((*code - kHighSurrogateFirst) << 10) +
                                    (*low - kLowSurrogateFirst);
                        } else {
                            pos_ = afterHigh;  // not a pair: the second escape is read on its own
                        }
                    }
                    if (*code >= kHighSurrogateFirst && *code <= kLowSurrogateLast) *code = kReplacementChar;
                    AppendUtf8(out, *code);
                    break;
                }
                default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    // Four hex digits of a \u escape.
    std::optional<unsigned> ReadHex4() {
        if (pos_ + 4 > s_.size()) return std::nullopt;
        unsigned code = 0;
        for (int i = 0; i < 4; ++i) {
            char h = s_[pos_++];
            code <<= 4;
            if (h >= '0' && h <= '9') code |= h - '0';
            else if (h >= 'a' && h <= 'f') code |= h - 'a' + 10;
            else if (h >= 'A' && h <= 'F') code |= h - 'A' + 10;
            else return std::nullopt;
        }
        return code;
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    std::optional<Value> ParseNumber() {
        size_t start = pos_;
        while (pos_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[pos_])) ||
                                    s_[pos_] == '-' || s_[pos_] == '+' || s_[pos_] == '.' ||
                                    s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
        }
        if (pos_ == start) return std::nullopt;
        std::string token(s_.substr(start, pos_ - start));
        char* end = nullptr;
        double d = std::strtod(token.c_str(), &end);
        if (end == nullptr || *end != '\0') return std::nullopt;
        return Value{d};
    }
};

void Write(std::string& out, const Value& v, int step, int level) {
    auto newline = [&](int lvl) {
        if (step <= 0) return;
        out.push_back('\n');
        out.append(static_cast<size_t>(lvl * step), ' ');
    };

    if (v.IsNull()) {
        out += "null";
    } else if (v.IsBool()) {
        out += std::get<bool>(v.data) ? "true" : "false";
    } else if (v.IsNumber()) {
        double d = std::get<double>(v.data);
        char buf[32];
        if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e15) {
            std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(d));
        } else {
            std::snprintf(buf, sizeof buf, "%.17g", d);
        }
        out += buf;
    } else if (v.IsString()) {
        out.push_back('"');
        for (unsigned char c : std::get<std::string>(v.data)) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof buf, "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
            }
        }
        out.push_back('"');
    } else if (v.IsArray()) {
        const auto& arr = std::get<Array>(v.data);
        out.push_back('[');
        for (size_t i = 0; i < arr.size(); ++i) {
            if (i) out.push_back(',');
            newline(level + 1);
            Write(out, arr[i], step, level + 1);
        }
        if (!arr.empty()) newline(level);
        out.push_back(']');
    } else {
        const auto& obj = std::get<Object>(v.data);
        out.push_back('{');
        for (size_t i = 0; i < obj.size(); ++i) {
            if (i) out.push_back(',');
            newline(level + 1);
            Write(out, Value{obj[i].first}, step, level + 1);
            out += step > 0 ? ": " : ":";
            Write(out, obj[i].second, step, level + 1);
        }
        if (!obj.empty()) newline(level);
        out.push_back('}');
    }
}

}  // namespace

std::optional<Value> Parse(std::string_view text) {
    return Parser(text).ParseDocument();
}

std::string Serialize(const Value& value, int indentStep) {
    std::string out;
    Write(out, value, indentStep, 0);
    return out;
}

}  // namespace batto::json
