#include "genesis/project/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace genesis::json {
namespace {

const std::string& empty_string() {
    static const std::string empty;
    return empty;
}

std::string format_double(double value) {
    if (!std::isfinite(value)) {
        return "0";
    }
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.12g", value);
    std::string out(buffer);
    if (out.find('e') != std::string::npos || out.find('E') != std::string::npos) {
        std::snprintf(buffer, sizeof(buffer), "%.17g", value);
        out.assign(buffer);
    }
    return out;
}

void escape_into(std::string& out, const std::string& text) {
    out.push_back('"');
    for (char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned char>(c));
                    out += buffer;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
}

class Parser {
public:
    Parser(std::string_view text, std::string* error) : text_(text), error_(error) {}

    bool parse_document(Value& out) {
        skip_space();
        if (!parse_value(out, 0)) {
            return false;
        }
        skip_space();
        if (pos_ != text_.size()) {
            return fail("trailing characters after the JSON value");
        }
        return true;
    }

private:
    bool fail(const std::string& message) {
        if (error_ != nullptr && error_->empty()) {
            *error_ = message + " at offset " + std::to_string(pos_);
        }
        return false;
    }

    void skip_space() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool literal(std::string_view word) {
        if (text_.compare(pos_, word.size(), word) != 0) {
            return fail("expected '" + std::string(word) + "'");
        }
        pos_ += word.size();
        return true;
    }

    bool parse_value(Value& out, int depth) {
        if (depth > 64) {
            return fail("nesting too deep");
        }
        skip_space();
        if (pos_ >= text_.size()) {
            return fail("unexpected end of input");
        }
        switch (text_[pos_]) {
            case '{': return parse_object(out, depth);
            case '[': return parse_array(out, depth);
            case '"': {
                std::string s;
                if (!parse_string(s)) {
                    return false;
                }
                out = Value::string(std::move(s));
                return true;
            }
            case 't':
                if (!literal("true")) return false;
                out = Value::boolean(true);
                return true;
            case 'f':
                if (!literal("false")) return false;
                out = Value::boolean(false);
                return true;
            case 'n':
                if (!literal("null")) return false;
                out = Value::null_value();
                return true;
            default:
                return parse_number(out);
        }
    }

    bool parse_number(Value& out) {
        const std::size_t start = pos_;
        if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) {
            ++pos_;
        }
        bool digits = false;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            ++pos_;
            digits = true;
        }
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
                digits = true;
            }
        }
        if (digits && pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) {
                ++pos_;
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (!digits) {
            return fail("expected a number");
        }
        out = Value::number_literal(std::string(text_.substr(start, pos_ - start)));
        return true;
    }

    bool parse_string(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') {
            return fail("expected a string");
        }
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') {
                return true;
            }
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) {
                return fail("unterminated escape");
            }
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned codepoint = 0;
                    if (!parse_hex4(codepoint)) {
                        return false;
                    }
                    if (codepoint >= 0xD800 && codepoint <= 0xDBFF && pos_ + 1 < text_.size() &&
                        text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        unsigned low = 0;
                        if (!parse_hex4(low)) {
                            return false;
                        }
                        if (low >= 0xDC00 && low <= 0xDFFF) {
                            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
                        }
                    }
                    append_utf8(out, codepoint);
                    break;
                }
                default:
                    return fail("invalid escape sequence");
            }
        }
        return fail("unterminated string");
    }

    bool parse_hex4(unsigned& out) {
        if (pos_ + 4 > text_.size()) {
            return fail("truncated unicode escape");
        }
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            out <<= 4;
            if (c >= '0' && c <= '9') {
                out |= static_cast<unsigned>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                out |= static_cast<unsigned>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                out |= static_cast<unsigned>(c - 'A' + 10);
            } else {
                return fail("invalid hex digit");
            }
        }
        return true;
    }

    static void append_utf8(std::string& out, unsigned codepoint) {
        if (codepoint < 0x80) {
            out.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }

    bool parse_array(Value& out, int depth) {
        ++pos_;
        out = Value::array();
        skip_space();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            Value element;
            if (!parse_value(element, depth + 1)) {
                return false;
            }
            out.push(std::move(element));
            skip_space();
            if (pos_ >= text_.size()) {
                return fail("unterminated array");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return fail("expected ',' or ']'");
        }
    }

    bool parse_object(Value& out, int depth) {
        ++pos_;
        out = Value::object();
        skip_space();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skip_space();
            std::string key;
            if (!parse_string(key)) {
                return false;
            }
            skip_space();
            if (pos_ >= text_.size() || text_[pos_] != ':') {
                return fail("expected ':'");
            }
            ++pos_;
            Value value;
            if (!parse_value(value, depth + 1)) {
                return false;
            }
            out.set(std::move(key), std::move(value));
            skip_space();
            if (pos_ >= text_.size()) {
                return fail("unterminated object");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return fail("expected ',' or '}'");
        }
    }

    std::string_view text_;
    std::string* error_ = nullptr;
    std::size_t pos_ = 0;
};

}  // namespace

Value Value::boolean(bool value) {
    Value out;
    out.type_ = Type::Bool;
    out.bool_ = value;
    return out;
}

Value Value::number(double value) {
    Value out;
    out.type_ = Type::Number;
    out.text_ = format_double(value);
    return out;
}

Value Value::integer(std::int64_t value) {
    Value out;
    out.type_ = Type::Number;
    out.text_ = std::to_string(value);
    return out;
}

Value Value::unsigned_integer(std::uint64_t value) {
    Value out;
    out.type_ = Type::Number;
    out.text_ = std::to_string(value);
    return out;
}

Value Value::number_literal(std::string literal) {
    Value out;
    out.type_ = Type::Number;
    out.text_ = std::move(literal);
    return out;
}

Value Value::string(std::string value) {
    Value out;
    out.type_ = Type::String;
    out.text_ = std::move(value);
    return out;
}

Value Value::array() {
    Value out;
    out.type_ = Type::Array;
    return out;
}

Value Value::object() {
    Value out;
    out.type_ = Type::Object;
    return out;
}

bool Value::as_bool(bool fallback) const noexcept {
    if (type_ == Type::Bool) {
        return bool_;
    }
    return fallback;
}

double Value::as_double(double fallback) const noexcept {
    if (type_ != Type::Number) {
        return fallback;
    }
    return std::strtod(text_.c_str(), nullptr);
}

std::int64_t Value::as_int64(std::int64_t fallback) const noexcept {
    if (type_ != Type::Number) {
        return fallback;
    }
    return static_cast<std::int64_t>(std::strtoll(text_.c_str(), nullptr, 10));
}

int Value::as_int(int fallback) const noexcept {
    if (type_ != Type::Number) {
        return fallback;
    }
    return static_cast<int>(std::strtol(text_.c_str(), nullptr, 10));
}

std::uint64_t Value::as_uint64(std::uint64_t fallback) const noexcept {
    if (type_ != Type::Number) {
        return fallback;
    }
    return static_cast<std::uint64_t>(std::strtoull(text_.c_str(), nullptr, 10));
}

const std::string& Value::as_string() const noexcept {
    if (type_ != Type::String) {
        return empty_string();
    }
    return text_;
}

std::size_t Value::size() const noexcept {
    if (type_ == Type::Array) {
        return array_.size();
    }
    if (type_ == Type::Object) {
        return object_.size();
    }
    return 0;
}

const Value& Value::at(std::size_t index) const noexcept {
    static const Value null_value_instance;
    if (type_ != Type::Array || index >= array_.size()) {
        return null_value_instance;
    }
    return array_[index];
}

void Value::push(Value value) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        array_.clear();
    }
    array_.push_back(std::move(value));
}

void Value::set(std::string key, Value value) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        object_.clear();
    }
    for (auto& member : object_) {
        if (member.first == key) {
            member.second = std::move(value);
            return;
        }
    }
    object_.emplace_back(std::move(key), std::move(value));
}

const Value* Value::find(std::string_view key) const noexcept {
    if (type_ != Type::Object) {
        return nullptr;
    }
    for (const auto& member : object_) {
        if (member.first == key) {
            return &member.second;
        }
    }
    return nullptr;
}

std::string Value::dump(int indent) const {
    std::string out;
    dump_to(out, indent, 0);
    return out;
}

void Value::dump_to(std::string& out, int indent, int depth) const {
    auto newline = [&out, indent, depth]() {
        if (indent >= 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent * depth), ' ');
        }
    };
    switch (type_) {
        case Type::Null:
            out += "null";
            break;
        case Type::Bool:
            out += bool_ ? "true" : "false";
            break;
        case Type::Number:
            out += text_.empty() ? "0" : text_;
            break;
        case Type::String:
            escape_into(out, text_);
            break;
        case Type::Array:
            if (array_.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (std::size_t i = 0; i < array_.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                newline();
                array_[i].dump_to(out, indent, depth + 1);
            }
            newline();
            out.push_back(']');
            break;
        case Type::Object:
            if (object_.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            for (std::size_t i = 0; i < object_.size(); ++i) {
                if (i > 0) {
                    out.push_back(',');
                }
                newline();
                escape_into(out, object_[i].first);
                out.push_back(':');
                if (indent >= 0) {
                    out.push_back(' ');
                }
                object_[i].second.dump_to(out, indent, depth + 1);
            }
            newline();
            out.push_back('}');
            break;
    }
}

std::optional<Value> Value::parse(std::string_view text, std::string* error) {
    std::string local_error;
    std::string* target = error != nullptr ? error : &local_error;
    target->clear();
    Parser parser(text, target);
    Value out;
    if (!parser.parse_document(out)) {
        return std::nullopt;
    }
    return out;
}

}  // namespace genesis::json
