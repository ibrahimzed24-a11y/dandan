#include "genesis/project/json.hpp"
#include "harness.hpp"

#include <string>

using genesis::json::Value;

TEST(json, parses_scalars) {
    auto number = Value::parse("42");
    CHECK(number.has_value());
    CHECK(number->is_number());
    CHECK_EQ(number->as_int(), 42);

    auto negative = Value::parse("-7.5");
    CHECK(negative.has_value());
    CHECK_NEAR(negative->as_double(), -7.5, 1e-12);

    auto text = Value::parse("\"hello\"");
    CHECK(text.has_value());
    CHECK_EQ(text->as_string(), std::string("hello"));

    auto truth = Value::parse("true");
    CHECK(truth.has_value());
    CHECK(truth->as_bool());

    auto nothing = Value::parse("null");
    CHECK(nothing.has_value());
    CHECK(nothing->is_null());
}

TEST(json, parses_nested_structures) {
    const char* text = R"({"a": [1, 2, {"b": "c"}], "d": {"e": false}})";
    auto parsed = Value::parse(text);
    CHECK(parsed.has_value());
    CHECK(parsed->is_object());
    const Value* a = parsed->find("a");
    CHECK(a != nullptr);
    CHECK_EQ(a->size(), static_cast<std::size_t>(3));
    CHECK_EQ(a->at(0).as_int(), 1);
    CHECK_EQ(a->at(2).find("b")->as_string(), std::string("c"));
    CHECK(!parsed->find("d")->find("e")->as_bool(true));
    CHECK(parsed->find("missing") == nullptr);
}

TEST(json, number_literals_survive_a_round_trip) {
    const char* text = "0.1";
    auto parsed = Value::parse(text);
    CHECK(parsed.has_value());
    CHECK_EQ(parsed->dump(-1), std::string("0.1"));

    // A 64-bit seed must not be mangled by floating point.
    auto seed = Value::parse("18446744073709551615");
    CHECK(seed.has_value());
    CHECK_EQ(seed->as_uint64(), 18446744073709551615ULL);
    CHECK_EQ(seed->dump(-1), std::string("18446744073709551615"));
}

TEST(json, member_order_is_preserved) {
    auto value = Value::object();
    value.set("z", Value::integer(1));
    value.set("a", Value::integer(2));
    value.set("m", Value::integer(3));
    CHECK_EQ(value.dump(-1), std::string("{\"z\":1,\"a\":2,\"m\":3}"));
    value.set("a", Value::integer(9));  // replace in place
    CHECK_EQ(value.dump(-1), std::string("{\"z\":1,\"a\":9,\"m\":3}"));
}

TEST(json, dump_and_parse_round_trip) {
    auto root = Value::object();
    root.set("name", Value::string("with \"quotes\" and \\ slash"));
    root.set("tabs", Value::string("a\tb\nc"));
    auto list = Value::array();
    for (int i = 0; i < 5; ++i) {
        list.push(Value::integer(i * 7));
    }
    root.set("list", std::move(list));
    root.set("flag", Value::boolean(true));

    const std::string dumped = root.dump(2);
    auto reparsed = Value::parse(dumped);
    CHECK(reparsed.has_value());
    CHECK_EQ(reparsed->dump(2), dumped);
    CHECK_EQ(reparsed->find("name")->as_string(), std::string("with \"quotes\" and \\ slash"));
    CHECK_EQ(reparsed->find("tabs")->as_string(), std::string("a\tb\nc"));
    CHECK_EQ(reparsed->find("list")->size(), static_cast<std::size_t>(5));
}

TEST(json, handles_escapes_and_unicode) {
    auto parsed = Value::parse(R"("\u00e9\u4e2d\n")");
    CHECK(parsed.has_value());
    CHECK_EQ(parsed->as_string(), std::string("\xC3\xA9\xE4\xB8\xAD\n"));

    auto slash = Value::parse(R"("a\/b")");
    CHECK_EQ(slash->as_string(), std::string("a/b"));
}

TEST(json, reports_errors) {
    std::string error;
    CHECK(!Value::parse("{", &error).has_value());
    CHECK(!error.empty());

    error.clear();
    CHECK(!Value::parse("{\"a\": 1} trailing", &error).has_value());
    CHECK(!error.empty());

    error.clear();
    CHECK(!Value::parse("\"unterminated", &error).has_value());
    CHECK(!error.empty());

    error.clear();
    CHECK(!Value::parse("{\"a\" 1}", &error).has_value());
    CHECK(!error.empty());

    error.clear();
    CHECK(!Value::parse("", &error).has_value());
    CHECK(!error.empty());

    error.clear();
    CHECK(!Value::parse("[1, 2", &error).has_value());
    CHECK(!error.empty());
}

TEST(json, empty_containers) {
    auto array = Value::parse("[]");
    CHECK(array.has_value());
    CHECK_EQ(array->size(), static_cast<std::size_t>(0));
    CHECK_EQ(array->dump(-1), std::string("[]"));

    auto object = Value::parse("{}");
    CHECK(object.has_value());
    CHECK_EQ(object->dump(-1), std::string("{}"));
}

TEST(json, accessors_fall_back_on_wrong_types) {
    auto text = Value::parse("\"text\"");
    CHECK_EQ(text->as_int(5), 5);
    CHECK_NEAR(text->as_double(1.5), 1.5, 1e-12);
    CHECK(text->as_bool(true));
    CHECK_EQ(text->size(), static_cast<std::size_t>(0));
    CHECK(text->at(0).is_null());
    CHECK_EQ(text->find("x"), nullptr);
}
