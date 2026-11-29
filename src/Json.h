// 自己实现的 JSON 值类型、解析器和序列化器（不依赖第三方库）。
// 对象保持插入顺序，便于导出的反馈文件可读、稳定。
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

class JsonError : public std::runtime_error {
public:
    JsonError(const std::string& message, size_t position)
        : std::runtime_error(message + " (at offset " + std::to_string(position) + ")"), position_(position) {}
    explicit JsonError(const std::string& message) : std::runtime_error(message), position_(0) {}
    size_t position() const { return position_; }

private:
    size_t position_;
};

class JsonValue {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    JsonValue() = default;
    JsonValue(bool b) : type_(Type::Bool), bool_(b) {}
    JsonValue(int n) : type_(Type::Number), number_(n) {}
    JsonValue(long long n) : type_(Type::Number), number_(static_cast<double>(n)) {}
    JsonValue(double n) : type_(Type::Number), number_(n) {}
    JsonValue(const char* s) : type_(Type::String), string_(s) {}
    JsonValue(std::string s) : type_(Type::String), string_(std::move(s)) {}

    static JsonValue array();
    static JsonValue object();

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool() const;
    double asNumber() const;
    int asInt() const;
    const std::string& asString() const;

    // 数组操作
    size_t size() const;
    const JsonValue& at(size_t index) const;
    void push(JsonValue value);

    // 对象操作
    bool has(const std::string& key) const;
    const JsonValue& get(const std::string& key) const;  // 缺失时抛出 JsonError
    JsonValue& set(const std::string& key, JsonValue value);
    const std::vector<std::string>& keys() const { return keys_; }

    // 带默认值的便捷读取，类型不符时同样返回默认值
    std::string stringOr(const std::string& key, const std::string& fallback) const;
    double numberOr(const std::string& key, double fallback) const;
    bool boolOr(const std::string& key, bool fallback) const;

    std::string dump(int indent = 2) const;
    static JsonValue parse(const std::string& text);

private:
    int findKeyIndex(const std::string& key) const;
    void dumpTo(std::string& out, int indent, int depth) const;
    void requireType(Type expected, const char* what) const;

    static void appendEscaped(std::string& out, const std::string& s);
    static void appendNumber(std::string& out, double n);
    static void appendIndent(std::string& out, int indent, int depth);

    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<JsonValue> items_;   // 数组元素，或对象的值（与 keys_ 一一对应）
    std::vector<std::string> keys_;  // 对象的键
};
