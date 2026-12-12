#include "Dreamscapes/ViewModels/Native/JsonValue.h"
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace vm = dreamscapes::vm;

static void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    const vm::Value source(vm::Object{
        {"null", vm::Value()},
        {"signed", vm::Value(std::int64_t(-5))},
        {"unsigned", vm::Value(std::numeric_limits<std::uint64_t>::max())},
        {"real", vm::Value(-0.25)},
        {"text", vm::Value("한글 \"확인\"")},
        {"array", vm::Value(vm::Array{vm::Value(true), vm::Value(false)})}
    });
    const auto encoded = vm::stringifyJson(source);
    require(bool(encoded), "native value was not encoded");
    const auto decoded = vm::parseJson(*encoded);
    require(decoded && *decoded == source, "native JSON round trip changed values");
    require(!vm::parseJson("{broken"), "invalid JSON was accepted");
    ii::json::Limits limits;
    limits.input_bytes = 2;
    require(!vm::parseJson("[123]", limits), "JSON input limit was ignored");
    const vm::Value bytes(ii::core::Bytes{std::byte{42}});
    require(!vm::stringifyJson(bytes), "binary data was silently encoded as JSON");
}
