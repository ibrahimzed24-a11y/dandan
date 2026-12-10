// A small, dependency-free JSON reader/writer.
//
// Why not a library: the blueprint forbids paid dependencies and asks for a
// license audit of everything shipped. A few hundred lines of JSON with tests
// is cheaper to audit than a third-party dependency, and it gives the project
// format two properties it needs:
//   * numbers keep their exact literal text, so 128 and 0.1 round-trip
//     unchanged instead of drifting through binary floating point;
//   * object members keep insertion order, so saving a loaded project produces
//     the same bytes.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace genesis::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;

    static Value null_value() { return Value(); }
    static Value boolean(bool value);
    static Value number(double value);
    static Value integer(std::int64_t value);
    static Value unsigned_integer(std::uint64_t value);
    static Value string(std::string value);
    static Value array();
    static Value object();

    // Number from its exact literal text, as produced by the parser.
    static Value number_literal(std::string literal);

    Type type() const noexcept { return type_; }
    bool is_null() const noexcept { return type_ == Type::Null; }
    bool is_bool() const noexcept { return type_ == Type::Bool; }
    bool is_number() const noexcept { return type_ == Type::Number; }
    bool is_string() const noexcept { return type_ == Type::String; }
    bool is_array() const noexcept { return type_ == Type::Array; }
    bool is_object() const noexcept { return type_ == Type::Object; }

    bool as_bool(bool fallback = false) const noexcept;
    double as_double(double fallback = 0.0) const noexcept;
    std::int64_t as_int64(std::int64_t fallback = 0) const noexcept;
    int as_int(int fallback = 0) const noexcept;
    std::uint64_t as_uint64(std::uint64_t fallback = 0) const noexcept;
    const std::string& as_string() const noexcept;

    // Arrays and objects.
    std::size_t size() const noexcept;
    bool empty() const noexcept { return size() == 0; }
    const Value& at(std::size_t index) const noexcept;
    const Value& operator[](std::size_t index) const noexcept { return at(index); }
    void push(Value value);

    // Objects: replaces an existing member in place, otherwise appends.
    void set(std::string key, Value value);
    const Value* find(std::string_view key) const noexcept;
    bool has(std::string_view key) const noexcept { return find(key) != nullptr; }
    const std::vector<std::pair<std::string, Value>>& members() const noexcept { return object_; }
    const std::vector<Value>& elements() const noexcept { return array_; }

    // Deterministic serialisation. indent < 0 gives a single line.
    std::string dump(int indent = 2) const;

    static std::optional<Value> parse(std::string_view text, std::string* error = nullptr);

private:
    void dump_to(std::string& out, int indent, int depth) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    std::string text_;  // number literal or string contents
    std::vector<Value> array_;
    std::vector<std::pair<std::string, Value>> object_;
};

}  // namespace genesis::json
