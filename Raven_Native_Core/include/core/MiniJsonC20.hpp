// ============================================================================
// NIRVEN LABS DEEP TECH - SOVEREIGN PURE C++20 JSON KERNEL
// Module: MiniJsonC20.hpp
// Purpose: Zero-dependency RFC 8259 JSON parser & serializer in ISO C++20 STL.
//          Replaces external nlohmann/json.hpp across unified Raven services.
// ============================================================================

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Raven::Core::Json {

class JsonValue;
using JsonArray  = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

class JsonValue {
public:
    using Variant = std::variant<
        std::nullptr_t,
        bool,
        int64_t,
        double,
        std::string,
        JsonArray,
        JsonObject
    >;

private:
    Variant data_{nullptr};

public:
    JsonValue() noexcept = default;
    JsonValue(std::nullptr_t) noexcept : data_(nullptr) {}
    JsonValue(bool b) noexcept : data_(b) {}
    JsonValue(int i) noexcept : data_(static_cast<int64_t>(i)) {}
    JsonValue(unsigned int u) noexcept : data_(static_cast<int64_t>(u)) {}
    JsonValue(int64_t i) noexcept : data_(i) {}
    JsonValue(uint64_t u) noexcept
        : data_(u <= static_cast<uint64_t>(INT64_MAX) ? Variant(static_cast<int64_t>(u))
                                                     : Variant(static_cast<double>(u))) {}
    JsonValue(double d) noexcept : data_(d) {}
    JsonValue(const char* s) : data_(s ? std::string(s) : std::string{}) {}
    JsonValue(std::string_view s) : data_(std::string(s)) {}
    JsonValue(std::string s) : data_(std::move(s)) {}
    JsonValue(JsonArray a) : data_(std::move(a)) {}
    JsonValue(JsonObject o) : data_(std::move(o)) {}

    static JsonValue make_array() { return JsonValue(JsonArray{}); }
    static JsonValue make_object() { return JsonValue(JsonObject{}); }

    static const JsonValue& null_ref() noexcept {
        static const JsonValue kNull{};
        return kNull;
    }

    bool is_null() const noexcept { return std::holds_alternative<std::nullptr_t>(data_); }
    bool is_bool() const noexcept { return std::holds_alternative<bool>(data_); }
    bool is_int() const noexcept { return std::holds_alternative<int64_t>(data_); }
    bool is_double() const noexcept { return std::holds_alternative<double>(data_); }
    bool is_number() const noexcept { return is_int() || is_double(); }
    bool is_string() const noexcept { return std::holds_alternative<std::string>(data_); }
    bool is_array() const noexcept { return std::holds_alternative<JsonArray>(data_); }
    bool is_object() const noexcept { return std::holds_alternative<JsonObject>(data_); }

    bool as_bool(bool def = false) const noexcept {
        if (const auto* p = std::get_if<bool>(&data_)) return *p;
        if (const auto* p = std::get_if<int64_t>(&data_)) return *p != 0;
        return def;
    }

    int64_t as_int(int64_t def = 0) const noexcept {
        if (const auto* p = std::get_if<int64_t>(&data_)) return *p;
        if (const auto* p = std::get_if<double>(&data_)) return static_cast<int64_t>(*p);
        if (const auto* p = std::get_if<bool>(&data_)) return *p ? 1 : 0;
        return def;
    }

    double as_double(double def = 0.0) const noexcept {
        if (const auto* p = std::get_if<double>(&data_)) return *p;
        if (const auto* p = std::get_if<int64_t>(&data_)) return static_cast<double>(*p);
        if (const auto* p = std::get_if<bool>(&data_)) return *p ? 1.0 : 0.0;
        return def;
    }

    std::string as_string(std::string def = {}) const {
        if (const auto* p = std::get_if<std::string>(&data_)) return *p;
        return def;
    }

    std::string_view as_string_view() const noexcept {
        if (const auto* p = std::get_if<std::string>(&data_)) return *p;
        return {};
    }

    const JsonArray& as_array() const noexcept {
        static const JsonArray kEmpty{};
        if (const auto* p = std::get_if<JsonArray>(&data_)) return *p;
        return kEmpty;
    }

    JsonArray* mutable_array() noexcept {
        return std::get_if<JsonArray>(&data_);
    }

    const JsonObject& as_object() const noexcept {
        static const JsonObject kEmpty{};
        if (const auto* p = std::get_if<JsonObject>(&data_)) return *p;
        return kEmpty;
    }

    JsonObject* mutable_object() noexcept {
        return std::get_if<JsonObject>(&data_);
    }

    size_t size() const noexcept {
        if (const auto* a = std::get_if<JsonArray>(&data_)) return a->size();
        if (const auto* o = std::get_if<JsonObject>(&data_)) return o->size();
        return 0;
    }

    bool empty() const noexcept { return size() == 0; }

    bool contains(std::string_view key) const noexcept {
        if (const auto* o = std::get_if<JsonObject>(&data_)) {
            return o->find(key) != o->end();
        }
        return false;
    }

    const JsonValue* find(std::string_view key) const noexcept {
        if (const auto* o = std::get_if<JsonObject>(&data_)) {
            auto it = o->find(key);
            if (it != o->end()) return &it->second;
        }
        return nullptr;
    }

    const JsonValue& operator[](std::string_view key) const noexcept {
        if (const auto* v = find(key)) return *v;
        return null_ref();
    }

    JsonValue& operator[](std::string_view key) {
        if (!is_object()) data_ = JsonObject{};
        auto& obj = std::get<JsonObject>(data_);
        auto it = obj.find(key);
        if (it != obj.end()) return it->second;
        auto [inserted, ok] = obj.emplace(std::string(key), JsonValue{});
        return inserted->second;
    }

    const JsonValue& operator[](size_t idx) const noexcept {
        if (const auto* a = std::get_if<JsonArray>(&data_)) {
            if (idx < a->size()) return (*a)[idx];
        }
        return null_ref();
    }

    void push_back(JsonValue v) {
        if (!is_array()) data_ = JsonArray{};
        std::get<JsonArray>(data_).push_back(std::move(v));
    }

    std::string value_str(std::string_view key, std::string def = {}) const {
        if (const auto* v = find(key); v && v->is_string()) return v->as_string();
        return def;
    }

    bool value_bool(std::string_view key, bool def = false) const noexcept {
        if (const auto* v = find(key); v && (v->is_bool() || v->is_int())) return v->as_bool(def);
        return def;
    }

    int64_t value_int(std::string_view key, int64_t def = 0) const noexcept {
        if (const auto* v = find(key); v && v->is_number()) return v->as_int(def);
        return def;
    }

    double value_double(std::string_view key, double def = 0.0) const noexcept {
        if (const auto* v = find(key); v && v->is_number()) return v->as_double(def);
        return def;
    }

    static std::string escape_string(std::string_view s) {
        std::string out;
        out.reserve(s.size() + 8);
        for (unsigned char c : s) {
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b";  break;
                case '\f': out += "\\f";  break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:
                    if (c < 0x20U) {
                        char buf[8]{};
                        std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
                    break;
            }
        }
        return out;
    }

    std::string dump(int indent = -1, int depth = 0) const {
        std::string out;
        dump_into(out, indent, depth);
        return out;
    }

private:
    void dump_into(std::string& out, int indent, int depth) const {
        if (is_null()) {
            out += "null";
            return;
        }
        if (const auto* b = std::get_if<bool>(&data_)) {
            out += (*b ? "true" : "false");
            return;
        }
        if (const auto* i = std::get_if<int64_t>(&data_)) {
            out += std::to_string(*i);
            return;
        }
        if (const auto* d = std::get_if<double>(&data_)) {
            if (!std::isfinite(*d)) {
                out += "null";
            } else {
                char buf[64]{};
                std::snprintf(buf, sizeof(buf), "%.10g", *d);
                out += buf;
            }
            return;
        }
        if (const auto* s = std::get_if<std::string>(&data_)) {
            out.push_back('"');
            out += escape_string(*s);
            out.push_back('"');
            return;
        }
        if (const auto* a = std::get_if<JsonArray>(&data_)) {
            if (a->empty()) {
                out += "[]";
                return;
            }
            out.push_back('[');
            for (size_t i = 0; i < a->size(); ++i) {
                if (i > 0) out.push_back(',');
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                }
                (*a)[i].dump_into(out, indent, depth + 1);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(depth * indent), ' ');
            }
            out.push_back(']');
            return;
        }
        if (const auto* o = std::get_if<JsonObject>(&data_)) {
            if (o->empty()) {
                out += "{}";
                return;
            }
            out.push_back('{');
            bool first = true;
            for (const auto& [k, v] : *o) {
                if (!first) out.push_back(',');
                first = false;
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                }
                out.push_back('"');
                out += escape_string(k);
                out += (indent >= 0 ? "\": " : "\":");
                v.dump_into(out, indent, depth + 1);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(depth * indent), ' ');
            }
            out.push_back('}');
        }
    }
};

namespace detail {

class Parser {
    std::string_view src_;
    size_t pos_{0};
    std::string err_;
    static constexpr int kMaxDepth = 256;

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const unsigned char c = static_cast<unsigned char>(src_[pos_]);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool fail(std::string msg) {
        if (err_.empty()) {
            err_ = std::move(msg) + " at offset " + std::to_string(pos_);
        }
        return false;
    }

    static bool hex4(std::string_view sv, uint32_t& out) noexcept {
        if (sv.size() < 4) return false;
        uint32_t v = 0;
        for (size_t i = 0; i < 4; ++i) {
            const char ch = sv[i];
            v <<= 4;
            if (ch >= '0' && ch <= '9') v |= static_cast<uint32_t>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') v |= static_cast<uint32_t>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') v |= static_cast<uint32_t>(ch - 'A' + 10);
            else return false;
        }
        out = v;
        return true;
    }

    static void append_utf8(std::string& dst, uint32_t cp) {
        if (cp <= 0x7FU) {
            dst.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFU) {
            dst.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else if (cp <= 0xFFFFU) {
            dst.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else {
            dst.push_back(static_cast<char>(0xF0U | ((cp >> 18) & 0x07U)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
            dst.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        }
    }

    bool parse_string(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return fail("Expected '\"'");
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const unsigned char c = static_cast<unsigned char>(src_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20U) return fail("Unescaped control char in string");
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= src_.size()) return fail("Unterminated escape");
            const char esc = src_[pos_++];
            switch (esc) {
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/');  break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    if (pos_ + 4 > src_.size()) return fail("Short \\u escape");
                    uint32_t cp = 0;
                    if (!hex4(src_.substr(pos_, 4), cp)) return fail("Invalid hex in \\u escape");
                    pos_ += 4;
                    if (cp >= 0xD800U && cp <= 0xDBFFU) {
                        if (pos_ + 6 <= src_.size() && src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            uint32_t low = 0;
                            if (hex4(src_.substr(pos_ + 2, 4), low) && low >= 0xDC00U && low <= 0xDFFFU) {
                                pos_ += 6;
                                cp = 0x10000U + (((cp - 0xD800U) << 10) | (low - 0xDC00U));
                            }
                        }
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    return fail("Invalid escape character");
            }
        }
        return fail("Unterminated string");
    }

    bool parse_number(JsonValue& out) {
        const size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        if (pos_ >= src_.size()) return fail("Invalid number");
        if (src_[pos_] == '0') {
            ++pos_;
        } else if (src_[pos_] >= '1' && src_[pos_] <= '9') {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        } else {
            return fail("Invalid number digit");
        }
        bool is_float = false;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                return fail("Expected digit after '.'");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
                return fail("Expected exponent digit");
            }
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }

        const std::string token(src_.substr(start, pos_ - start));
        char* endp = nullptr;
        if (!is_float) {
            errno = 0;
            const long long iv = std::strtoll(token.c_str(), &endp, 10);
            if (errno == 0 && endp == token.c_str() + token.size()) {
                out = JsonValue(static_cast<int64_t>(iv));
                return true;
            }
        }
        const double dv = std::strtod(token.c_str(), &endp);
        if (endp != token.c_str() + token.size() || !std::isfinite(dv)) {
            return fail("Out of range number");
        }
        out = JsonValue(dv);
        return true;
    }

public:
    explicit Parser(std::string_view s) noexcept : src_(s) {}

    bool parse_root(JsonValue& out) {
        // Strip UTF-8 BOM if present
        if (src_.size() >= 3 &&
            static_cast<unsigned char>(src_[0]) == 0xEF &&
            static_cast<unsigned char>(src_[1]) == 0xBB &&
            static_cast<unsigned char>(src_[2]) == 0xBF) {
            pos_ = 3;
        }
        if (!parse_value(out, 0)) return false;
        skip_ws();
        if (pos_ != src_.size()) return fail("Trailing characters after root value");
        return true;
    }

    const std::string& error() const noexcept { return err_; }

private:
    bool parse_value(JsonValue& out, int depth) {
        if (depth > kMaxDepth) return fail("Max JSON depth exceeded");
        skip_ws();
        if (pos_ >= src_.size()) return fail("Unexpected end of JSON");
        const char c = src_[pos_];
        if (c == '{') return parse_object(out, depth + 1);
        if (c == '[') return parse_array(out, depth + 1);
        if (c == '"') {
            std::string s;
            if (!parse_string(s)) return false;
            out = JsonValue(std::move(s));
            return true;
        }
        if (c == 't') {
            if (src_.substr(pos_, 4) == "true") {
                pos_ += 4;
                out = JsonValue(true);
                return true;
            }
            return fail("Invalid literal");
        }
        if (c == 'f') {
            if (src_.substr(pos_, 5) == "false") {
                pos_ += 5;
                out = JsonValue(false);
                return true;
            }
            return fail("Invalid literal");
        }
        if (c == 'n') {
            if (src_.substr(pos_, 4) == "null") {
                pos_ += 4;
                out = JsonValue(nullptr);
                return true;
            }
            return fail("Invalid literal");
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number(out);
        }
        return fail("Unexpected token");
    }

    bool parse_array(JsonValue& out, int depth) {
        ++pos_; // '['
        JsonArray arr;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            out = JsonValue(std::move(arr));
            return true;
        }
        while (true) {
            JsonValue elem;
            if (!parse_value(elem, depth)) return false;
            arr.push_back(std::move(elem));
            skip_ws();
            if (pos_ >= src_.size()) return fail("Unterminated array");
            if (src_[pos_] == ']') {
                ++pos_;
                out = JsonValue(std::move(arr));
                return true;
            }
            if (src_[pos_] != ',') return fail("Expected ',' or ']' in array");
            ++pos_;
        }
    }

    bool parse_object(JsonValue& out, int depth) {
        ++pos_; // '{'
        JsonObject obj;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            out = JsonValue(std::move(obj));
            return true;
        }
        while (true) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (pos_ >= src_.size() || src_[pos_] != ':') return fail("Expected ':' after key");
            ++pos_;
            JsonValue val;
            if (!parse_value(val, depth)) return false;
            obj.insert_or_assign(std::move(key), std::move(val));
            skip_ws();
            if (pos_ >= src_.size()) return fail("Unterminated object");
            if (src_[pos_] == '}') {
                ++pos_;
                out = JsonValue(std::move(obj));
                return true;
            }
            if (src_[pos_] != ',') return fail("Expected ',' or '}' in object");
            ++pos_;
        }
    }
};

} // namespace detail

inline std::optional<JsonValue> parse(std::string_view input, std::string* err_out = nullptr) {
    detail::Parser p(input);
    JsonValue v;
    if (!p.parse_root(v)) {
        if (err_out) *err_out = p.error();
        return std::nullopt;
    }
    return v;
}

inline JsonValue parse_or_throw(std::string_view input) {
    std::string err;
    auto res = parse(input, &err);
    if (!res.has_value()) {
        throw std::runtime_error("MiniJsonC20 parse error: " + err);
    }
    return std::move(*res);
}

inline std::optional<JsonValue> parse_file(const std::string& path, std::string* err_out = nullptr) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        if (err_out) *err_out = "Cannot open file: " + path;
        return std::nullopt;
    }
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::string content;
    if (sz > 0) {
        content.resize(static_cast<size_t>(sz));
        const size_t n = std::fread(content.data(), 1, content.size(), f);
        content.resize(n);
    }
    std::fclose(f);
    return parse(content, err_out);
}

} // namespace Raven::Core::Json
