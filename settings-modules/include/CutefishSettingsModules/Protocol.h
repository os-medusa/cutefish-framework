// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cutefish::csm {
inline constexpr int protocolVersion = 1;
inline constexpr std::size_t maxFrame = 65536; // including LF
inline constexpr int pageSize = 24;
enum class Method { Page, List, Details, Set };
enum class Status { Ok, Partial, Error };
using Value = std::variant<bool, std::string, int32_t>;
enum class Kind { Toggle, Combo, Slider };
struct Choice {
    std::string id, label;
};
struct Control {
    std::string id, label;
    Kind kind = Kind::Toggle;
    Value value = false;
    std::vector<Choice> choices;
    int32_t minimum = 0, maximum = 100;
};
struct FormSection {
    std::string title;
    std::vector<Control> controls;
};
bool accepts(const Control&, const Value&);
struct Request {
    Method method = Method::Page;
    int64_t id = 0;
    std::string locale, view, filter, query, item, control;
    int offset = 0, limit = pageSize;
    bool allowControls = false; // local package capability, never serialized
    Value value = false;
    std::optional<Control> declared; // the process's last negotiated descriptor
};
struct Row {
    std::string id, title, subtitle;
};
struct Field {
    std::string label, value;
};
struct Reply {
    Status status = Status::Error;
    std::string message, title;
    std::vector<Choice> views, filters;
    std::vector<Row> rows;
    std::vector<Field> fields;
    bool more = false, collection = false;
    std::vector<FormSection> sections;
    std::optional<Value> value;
};
// LF is appended by the transport; parseReply consumes exactly one JSON object, without LF.
std::optional<std::string> encodeRequest(const Request&);
std::optional<Reply> parseReply(std::string_view json, const Request&);
bool validText(std::string_view, std::size_t maxBytes, bool allowEmpty = false);
}
