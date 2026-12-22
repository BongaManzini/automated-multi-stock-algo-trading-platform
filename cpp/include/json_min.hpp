#pragma once

#include <cctype>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace algo::json {

struct Value;
using Object = std::map<std::string, Value>;
using Array = std::vector<Value>;

struct Value {
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;
    Storage data;

    Value() : data(nullptr) {}
    Value(std::nullptr_t) : data(nullptr) {}
    Value(bool b) : data(b) {}
    Value(int i) : data(static_cast<double>(i)) {}
    Value(long long i) : data(static_cast<double>(i)) {}
    Value(double d) : data(d) {}
    Value(const char* s) : data(std::string(s)) {}
    Value(std::string s) : data(std::move(s)) {}
    Value(Array a) : data(std::move(a)) {}
    Value(Object o) : data(std::move(o)) {}

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool is_bool() const { return std::holds_alternative<bool>(data); }
    bool is_number() const { return std::holds_alternative<double>(data); }
    bool is_string() const { return std::holds_alternative<std::string>(data); }
    bool is_array() const { return std::holds_alternative<Array>(data); }
    bool is_object() const { return std::holds_alternative<Object>(data); }

    bool as_bool(bool fallback = false) const {
        return is_bool() ? std::get<bool>(data) : fallback;
    }

    double as_number(double fallback = 0.0) const {
        if (is_number()) return std::get<double>(data);
        if (is_string()) {
            try { return std::stod(std::get<std::string>(data)); } catch (...) {}
        }
        return fallback;
    }

    int as_int(int fallback = 0) const {
        return static_cast<int>(as_number(static_cast<double>(fallback)));
    }

    std::string as_string(const std::string& fallback = "") const {
        if (is_string()) return std::get<std::string>(data);
        if (is_number()) {
            std::ostringstream oss;
            oss << std::get<double>(data);
            return oss.str();
        }
        if (is_bool()) return std::get<bool>(data) ? "true" : "false";
        return fallback;
    }

    const Array& as_array() const {
        static const Array empty;
        return is_array() ? std::get<Array>(data) : empty;
    }

    const Object& as_object() const {
        static const Object empty;
        return is_object() ? std::get<Object>(data) : empty;
    }

    bool contains(const std::string& key) const {
        if (!is_object()) return false;
        const auto& obj = std::get<Object>(data);
        return obj.find(key) != obj.end();
    }

    const Value& get(const std::string& key) const {
        static const Value null_val;
        if (!is_object()) return null_val;
        const auto& obj = std::get<Object>(data);
        auto it = obj.find(key);
        return (it != obj.end()) ? it->second : null_val;
    }

    Value& operator[](const std::string& key) {
        if (!is_object()) data = Object{};
        return std::get<Object>(data)[key];
    }

    static std::string escape(const std::string& s) {
        std::ostringstream oss;
        for (unsigned char c : s) {
            switch (c) {
                case '"': oss << "\\\""; break;
                case '\\': oss << "\\\\"; break;
                case '\b': oss << "\\b"; break;
                case '\f': oss << "\\f"; break;
                case '\n': oss << "\\n"; break;
                case '\r': oss << "\\r"; break;
                case '\t': oss << "\\t"; break;
                default:
                    if (c < 0x20) {
                        oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
                    } else {
                        oss << c;
                    }
            }
        }
        return oss.str();
    }

    std::string dump() const {
        if (is_null()) return "null";
        if (is_bool()) return std::get<bool>(data) ? "true" : "false";
        if (is_number()) {
            double v = std::get<double>(data);
            if (!std::isfinite(v)) return "null";
            std::ostringstream oss;
            oss << std::setprecision(12) << v;
            return oss.str();
        }
        if (is_string()) return "\"" + escape(std::get<std::string>(data)) + "\"";
        if (is_array()) {
            std::string out = "[";
            const auto& arr = std::get<Array>(data);
            for (size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) out += ",";
                out += arr[i].dump();
            }
            out += "]";
            return out;
        }
        std::string out = "{";
        const auto& obj = std::get<Object>(data);
        bool first = true;
        for (const auto& [k, v] : obj) {
            if (!first) out += ",";
            first = false;
            out += "\"" + escape(k) + "\":" + v.dump();
        }
        out += "}";
        return out;
    }
};

class Parser {
public:
    explicit Parser(const std::string& src) : s_(src), pos_(0) {}

    Value parse() {
        skip_ws();
        Value v = parse_value();
        skip_ws();
        return v;
    }

private:
    const std::string& s_;
    size_t pos_;

    void skip_ws() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
    char next() { return pos_ < s_.size() ? s_[pos_++] : '\0'; }

    Value parse_value() {
        skip_ws();
        char c = peek();
        if (c == '{') return parse_object();
        if (c == '[') return parse_array();
        if (c == '"') return Value(parse_string());
        if (c == 't') { expect("true"); return Value(true); }
        if (c == 'f') { expect("false"); return Value(false); }
        if (c == 'n') { expect("null"); return Value(nullptr); }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return Value(parse_number());
        throw std::runtime_error("Unexpected character in JSON");
    }

    void expect(const char* lit) {
        while (*lit) {
            if (next() != *lit++) throw std::runtime_error("Invalid literal in JSON");
        }
    }

    std::string parse_string() {
        if (next() != '"') throw std::runtime_error("Expected '\"'");
        std::string out;
        while (pos_ < s_.size()) {
            char c = next();
            if (c == '"') return out;
            if (c == '\\') {
                char esc = next();
                switch (esc) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (pos_ + 4 <= s_.size()) {
                            unsigned int cp = std::stoul(s_.substr(pos_, 4), nullptr, 16);
                            pos_ += 4;
                            if (cp < 0x80) out += static_cast<char>(cp);
                            else out += '?';
                        }
                        break;
                    }
                    default: out += esc;
                }
            } else {
                out += c;
            }
        }
        throw std::runtime_error("Unterminated JSON string");
    }

    double parse_number() {
        size_t start = pos_;
        if (peek() == '-') ++pos_;
        while (std::isdigit(static_cast<unsigned char>(peek()))) ++pos_;
        if (peek() == '.') {
            ++pos_;
            while (std::isdigit(static_cast<unsigned char>(peek()))) ++pos_;
        }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') ++pos_;
            while (std::isdigit(static_cast<unsigned char>(peek()))) ++pos_;
        }
        return std::stod(s_.substr(start, pos_ - start));
    }

    Value parse_array() {
        next(); // '['
        Array arr;
        skip_ws();
        if (peek() == ']') { next(); return Value(arr); }
        while (true) {
            arr.push_back(parse_value());
            skip_ws();
            if (peek() == ',') { next(); continue; }
            if (peek() == ']') { next(); break; }
            throw std::runtime_error("Expected ',' or ']' in array");
        }
        return Value(arr);
    }

    Value parse_object() {
        next(); // '{'
        Object obj;
        skip_ws();
        if (peek() == '}') { next(); return Value(obj); }
        while (true) {
            skip_ws();
            std::string key = parse_string();
            skip_ws();
            if (next() != ':') throw std::runtime_error("Expected ':' in object");
            obj[key] = parse_value();
            skip_ws();
            if (peek() == ',') { next(); continue; }
            if (peek() == '}') { next(); break; }
            throw std::runtime_error("Expected ',' or '}' in object");
        }
        return Value(obj);
    }
};

inline Value parse(const std::string& src) {
    return Parser(src).parse();
}

} // namespace algo::json
