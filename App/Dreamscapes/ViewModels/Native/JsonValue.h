#pragma once

#include "ViewValue.h"
#include <iiJson/CoreValue.h>
#include <iiJson/Json.h>

namespace dreamscapes::vm {

// The application uses Core values for its view models. iiJson owns a separate
// value type, so cross the boundary explicitly through the SDK's adapter.
[[nodiscard]] inline ii::json::Result<Value> parseJson(std::string_view input, ii::json::Limits limits = {}) {
    const auto parsed = ii::json::parse(input, limits);
    if (!parsed) return std::unexpected(parsed.error());
    return ii::json::interop::toCore(*parsed);
}

[[nodiscard]] inline ii::json::Result<std::string> stringifyJson(const Value &value, ii::json::Limits limits = {}) {
    return ii::json::stringify(ii::json::interop::fromCore(value), limits);
}

} // namespace dreamscapes::vm
