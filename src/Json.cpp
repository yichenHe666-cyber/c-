#include "Json.h"

#include <charconv>
#include <cmath>

JsonValue JsonValue::array() {
    JsonValue v;
    v.type_ = Type::Array;
    return v;
}

JsonValue JsonValue::object() {
    JsonValue v;
    v.type_ = Type::Object;
    return v;
}

void JsonValue::requireType(Type expected, const char* what) const {
    if (type_ != expected) {
        throw JsonError(std::string("JSON value is not ") + what);
    }
}

bool JsonValue::asBool() const {
    requireType(Type::Bool, "a boolean");
    return bool_;
}

double JsonValue::asNumber() const {
    requireType(Type::Number, "a number");
    return number_;
}

int JsonValue::asInt() const {
    const double n = asNumber();
    if (!std::isfinite(n) || n > 2147483647.0 || n < -2147483648.0) {
        throw JsonError("JSON number out of int range");
    }
    return static_cast<int>(std::lround(n));
}

const std::string& JsonValue::asString() const {
    requireType(Type::String, "a string");
    return string_;
}

size_t JsonValue::size() const {
    if (type_ != Type::Array && type_ != Type::Object) {
        return 0;
    }
    return items_.size();
}

const JsonValue& JsonValue::at(size_t index) const {
    requireType(Type::Array, "an array");
    if (index >= items_.size()) {
        throw JsonError("JSON array index out of range");
    }
    return items_[index];
}

void JsonValue::push(JsonValue value) {
    requireType(Type::Array, "an array");
    items_.push_back(std::move(value));
}

bool JsonValue::has(const std::string& key) const {
    if (type_ != Type::Object) {
        return false;
    }
    for (const auto& k : keys_) {
        if (k == key) {
            return true;
        }
    }
    return false;
}

const JsonValue& JsonValue::get(const std::string& key) const {
    requireType(Type::Object, "an object");
    for (size_t i = 0; i < keys_.size(); ++i) {
        if (keys_[i] == key) {
            return items_[i];
        }
    }
    throw JsonError("missing JSON key: " + key);
}

JsonValue& JsonValue::set(const std::string& key, JsonValue value) {
    requireType(Type::Object, "an object");
    for (size_t i = 0; i < keys_.size(); ++i) {
        if (keys_[i] == key) {
            items_[i] = std::move(value);
            return items_[i];
        }
    }
    keys_.push_back(key);
    items_.push_back(std::move(value));
    return items_.back();
}

std::string JsonValue::stringOr(const std::string& key, const std::string& fallback) const {
    if (!has(key) || !get(key).isString()) {
        return fallback;
    }
    return get(key).string_;
}

double JsonValue::numberOr(const std::string& key, double fallback) const {
    if (!has(key) || !get(key).isNumber()) {
        return fallback;
    }
    return get(key).number_;
}

bool JsonValue::boolOr(const std::string& key, bool fallback) const {
    if (!has(key) || !get(key).isBool()) {
        return fallback;
    }
    return get(key).bool_;
}

// ------------------------------------------------------------------ 序列化

static void appendEscaped(std::string& out, const std::string& s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hex[c >> 4]);
                    out.push_back(hex[c & 0xF]);
                } else {
                    out.push_back(static_cast<char>(c));  // UTF-8 原样输出
                }
        }
    }
    out.push_back('"');
}

static void appendNumber(std::string& out, double n) {
    if (!std::isfinite(n)) {
        out += "null";  // JSON 不支持 NaN/Inf
        return;
    }
    if (n == std::floor(n) && std::fabs(n) < 1e15) {
        out += std::to_string(static_cast<long long>(n));
        return;
    }
    char buf[64];
    auto res = std::to_chars(buf, buf + sizeof(buf), n);
    out.append(buf, res.ptr);
}

static void appendIndent(std::string& out, int indent, int depth) {
    if (indent > 0) {
        out.push_back('\n');
        out.append(static_cast<size_t>(indent * depth), ' ');
    }
}

void JsonValue::dumpTo(std::string& out, int indent, int depth) const {
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: appendNumber(out, number_); break;
        case Type::String: appendEscaped(out, string_); break;
        case Type::Array:
            if (items_.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (size_t i = 0; i < items_.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                appendIndent(out, indent, depth + 1);
                items_[i].dumpTo(out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out.push_back(']');
            break;
        case Type::Object:
            if (items_.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            for (size_t i = 0; i < items_.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                appendIndent(out, indent, depth + 1);
                appendEscaped(out, keys_[i]);
                out += indent > 0 ? ": " : ":";
                items_[i].dumpTo(out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out.push_back('}');
            break;
    }
}

std::string JsonValue::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

// ------------------------------------------------------------------ 解析

namespace {

class Parser {
public:
    explicit Parser(const std::string& text) : s_(text) {}

    JsonValue parseDocument() {
        // 跳过 UTF-8 BOM
        if (s_.size() >= 3 && static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB && static_cast<unsigned char>(s_[2]) == 0xBF) {
            pos_ = 3;
        }
        JsonValue v = parseValue(0);
        skipSpace();
        if (pos_ != s_.size()) {
            fail("unexpected trailing characters");
        }
        return v;
    }

private:
    static constexpr int kMaxDepth = 256;

    [[noreturn]] void fail(const std::string& message) const { throw JsonError(message, pos_); }

    void skipSpace() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) {
            ++pos_;
        }
    }

    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }

    void expectLiteral(const char* literal) {
        for (const char* p = literal; *p; ++p) {
            if (peek() != *p) {
                fail(std::string("invalid literal, expected ") + literal);
            }
            ++pos_;
        }
    }

    JsonValue parseValue(int depth) {
        if (depth > kMaxDepth) {
            fail("JSON nesting too deep");
        }
        skipSpace();
        const char c = peek();
        if (c == '{') {
            return parseObject(depth);
        }
        if (c == '[') {
            return parseArray(depth);
        }
        if (c == '"') {
            return JsonValue(parseString());
        }
        if (c == 't') {
            expectLiteral("true");
            return JsonValue(true);
        }
        if (c == 'f') {
            expectLiteral("false");
            return JsonValue(false);
        }
        if (c == 'n') {
            expectLiteral("null");
            return JsonValue();
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return JsonValue(parseNumber());
        }
        fail("unexpected character");
    }

    JsonValue parseObject(int depth) {
        JsonValue obj = JsonValue::object();
        ++pos_;  // '{'
        skipSpace();
        if (peek() == '}') {
            ++pos_;
            return obj;
        }
        while (true) {
            skipSpace();
            if (peek() != '"') {
                fail("expected object key");
            }
            std::string key = parseString();
            skipSpace();
            if (peek() != ':') {
                fail("expected ':'");
            }
            ++pos_;
            obj.set(key, parseValue(depth + 1));
            skipSpace();
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == '}') {
                ++pos_;
                return obj;
            }
            fail("expected ',' or '}'");
        }
    }

    JsonValue parseArray(int depth) {
        JsonValue arr = JsonValue::array();
        ++pos_;  // '['
        skipSpace();
        if (peek() == ']') {
            ++pos_;
            return arr;
        }
        while (true) {
            arr.push(parseValue(depth + 1));
            skipSpace();
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == ']') {
                ++pos_;
                return arr;
            }
            fail("expected ',' or ']'");
        }
    }

    double parseNumber() {
        const size_t start = pos_;
        if (peek() == '-') {
            ++pos_;
        }
        if (!(peek() >= '0' && peek() <= '9')) {
            fail("invalid number");
        }
        while (peek() >= '0' && peek() <= '9') {
            ++pos_;
        }
        if (peek() == '.') {
            ++pos_;
            if (!(peek() >= '0' && peek() <= '9')) {
                fail("invalid fraction");
            }
            while (peek() >= '0' && peek() <= '9') {
                ++pos_;
            }
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') {
                ++pos_;
            }
            if (!(peek() >= '0' && peek() <= '9')) {
                fail("invalid exponent");
            }
            while (peek() >= '0' && peek() <= '9') {
                ++pos_;
            }
        }
        double value = 0.0;
        auto res = std::from_chars(s_.data() + start, s_.data() + pos_, value);
        if (res.ec != std::errc()) {
            fail("number out of range");
        }
        return value;
    }

    unsigned parseHex4() {
        if (pos_ + 4 > s_.size()) {
            fail("truncated \\u escape");
        }
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') {
                v |= static_cast<unsigned>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<unsigned>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<unsigned>(c - 'A' + 10);
            } else {
                fail("invalid hex digit");
            }
        }
        return v;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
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

    std::string parseString() {
        ++pos_;  // 开头的 '"'
        std::string out;
        while (true) {
            if (pos_ >= s_.size()) {
                fail("unterminated string");
            }
            const char c = s_[pos_++];
            if (c == '"') {
                return out;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                fail("control character in string");
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            const char e = pos_ < s_.size() ? s_[pos_++] : '\0';
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = parseHex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF) {  // 代理对
                        if (pos_ + 2 > s_.size() || s_[pos_] != '\\' || s_[pos_ + 1] != 'u') {
                            fail("unpaired surrogate");
                        }
                        pos_ += 2;
                        const unsigned low = parseHex4();
                        if (low < 0xDC00 || low > 0xDFFF) {
                            fail("invalid low surrogate");
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        fail("unpaired surrogate");
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("invalid escape");
            }
        }
    }

    const std::string& s_;
    size_t pos_ = 0;
};

}  // namespace

JsonValue JsonValue::parse(const std::string& text) {
    return Parser(text).parseDocument();
}
