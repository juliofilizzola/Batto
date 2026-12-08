#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <string>
#include <variant>
#include <vector>

// Minimal JSON reader/writer, enough for settings.json. Object keys keep their order.
namespace batto::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;

struct Value {
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data = nullptr;

    bool IsNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool IsBool() const { return std::holds_alternative<bool>(data); }
    bool IsNumber() const { return std::holds_alternative<double>(data); }
    bool IsString() const { return std::holds_alternative<std::string>(data); }
    bool IsArray() const { return std::holds_alternative<Array>(data); }
    bool IsObject() const { return std::holds_alternative<Object>(data); }

    // Object lookup by exact key; nullptr when missing or not an object.
    const Value* Find(std::string_view key) const;
};

std::optional<Value> Parse(std::string_view text);
std::string Serialize(const Value& value, int indentStep = 2);

}  // namespace batto::json
