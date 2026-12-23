// SPDX-License-Identifier: BSD-3-Clause
#include "json_keys.h"
#include <CutefishSettingsModules/Protocol.h>
#include <algorithm>
#include <json-c/json.h>
#include <memory>
#include <set>

namespace cutefish::csm {
using J = json_object;
using Json = std::unique_ptr<J, decltype(&json_object_put)>;
bool validText(std::string_view s, size_t max, bool allowEmpty)
{
    if (s.size() > max || (s.empty() && !allowEmpty))
        return false;
    for (size_t i = 0; i < s.size();) {
        unsigned c = (unsigned char)s[i++];
        uint32_t u = c;
        if (c >= 128) {
            int n = c >= 0xc2 && c <= 0xdf ? 1 : c >= 0xe0 && c <= 0xef ? 2 : c >= 0xf0 && c <= 0xf4 ? 3 : 0;
            if (!n || i + n > s.size())
                return false;
            u = c & (0x7f >> (n + 1));
            for (int j = 0; j < n; ++j) {
                unsigned b = (unsigned char)s[i++];
                if ((b & 0xc0) != 0x80)
                    return false;
                u = (u << 6) | (b & 63);
            }
            if ((n == 2 && u < 0x800) || (n == 3 && u < 0x10000) || (u >= 0xd800 && u <= 0xdfff) || u > 0x10ffff)
                return false;
        }
        if (u < 32 || (u >= 127 && u <= 159) || u == 0x061c || u == 0x200e || u == 0x200f
            || (u >= 0x2028 && u <= 0x202e) || (u >= 0x2066 && u <= 0x2069))
            return false;
    }
    return true;
}
namespace {
bool token(std::string_view s, bool empty = false)
{
    return (empty || !s.empty()) && s.size() <= 128 && std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
            || c == '.';
    });
}
J* get(J* o, const char* k)
{
    J* v = nullptr;
    return o && json_object_object_get_ex(o, k, &v) ? v : nullptr;
}
bool only(J* o, std::initializer_list<std::string_view> allowed)
{
    if (!json_object_is_type(o, json_type_object))
        return false;
    json_object_object_foreach(o, key, v)
    {
        (void)v;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
            return false;
    }
    return true;
}
bool integer(J* v, int64_t n) { return json_object_is_type(v, json_type_int) && json_object_get_int64(v) == n; }
bool txt(J* o, const char* k, std::string& out, size_t limit, bool optional = false)
{
    J* v = nullptr;
    if (!json_object_object_get_ex(o, k, &v))
        return optional;
    if (!json_object_is_type(v, json_type_string))
        return false;
    std::string_view s(json_object_get_string(v), json_object_get_string_len(v));
    if (!validText(s, limit, optional))
        return false;
    out = s;
    return true;
}
template <class F> bool each(J* a, size_t limit, F visit)
{
    if (!json_object_is_type(a, json_type_array) || json_object_array_length(a) > limit)
        return false;
    for (size_t i = 0; i < json_object_array_length(a); ++i)
        if (!visit(json_object_array_get_idx(a, i)))
            return false;
    return true;
}
bool choices(J* a, size_t limit, std::vector<Choice>& list)
{
    std::set<std::string> ids;
    return each(a, limit, [&](J* v) {
        Choice c;
        if (!only(v, { "id", "label" }) || !txt(v, "id", c.id, 128) || !token(c.id)
            || !txt(v, "label", c.label, 256) || !ids.insert(c.id).second)
            return false;
        list.push_back(std::move(c));
        return true;
    });
}
bool readValue(J* j, const Control& control, Value& result)
{
    if (json_object_is_type(j, json_type_boolean))
        result = bool(json_object_get_boolean(j));
    else if (json_object_is_type(j, json_type_int)) {
        const int64_t n = json_object_get_int64(j);
        if (n < -100000 || n > 100000)
            return false;
        result = int32_t(n);
    } else if (json_object_is_type(j, json_type_string)) {
        std::string_view val(json_object_get_string(j), json_object_get_string_len(j));
        if (!token(val))
            return false;
        result = std::string(val);
    } else
        return false;
    return accepts(control, result);
}
bool sections(J* json, std::vector<FormSection>& result)
{
    std::set<std::string> ids;
    return each(json, 16, [&](J* item) {
        FormSection section;
        if (!only(item, { "title", "controls" }) || !txt(item, "title", section.title, 256))
            return false;
        if (!each(get(item, "controls"), 64,
                [&](J* descriptor) {
                    Control c;
                    std::string type;
                    if (!json_object_is_type(descriptor, json_type_object) || !txt(descriptor, "id", c.id, 128)
                        || !token(c.id) || !txt(descriptor, "label", c.label, 256)
                        || !txt(descriptor, "type", type, 8) || !ids.insert(c.id).second || ids.size() > 64)
                        return false;
                    if (type == "toggle") {
                        if (!only(descriptor, { "type", "id", "label", "value" }))
                            return false;
                        c.kind = Kind::Toggle;
                    } else if (type == "combo") {
                        if (!only(descriptor, { "type", "id", "label", "value", "choices" })
                            || !choices(get(descriptor, "choices"), 32, c.choices) || c.choices.empty())
                            return false;
                        c.kind = Kind::Combo;
                    } else if (type == "slider") {
                        auto lo = get(descriptor, "min"), hi = get(descriptor, "max");
                        if (!only(descriptor, { "type", "id", "label", "value", "min", "max" })
                            || !json_object_is_type(lo, json_type_int) || !json_object_is_type(hi, json_type_int))
                            return false;
                        auto l = json_object_get_int64(lo), h = json_object_get_int64(hi);
                        if (l < -100000 || h > 100000 || l >= h)
                            return false;
                        c.kind = Kind::Slider;
                        c.minimum = int32_t(l);
                        c.maximum = int32_t(h);
                    } else
                        return false;
                    if (!readValue(get(descriptor, "value"), c, c.value))
                        return false;
                    section.controls.push_back(std::move(c));
                    return true;
                })
            || section.controls.empty())
            return false;
        result.push_back(std::move(section));
        return true;
    }) && !result.empty();
}
void add(J* o, const char* name, const std::string& value)
{
    json_object_object_add(o, name, json_object_new_string_len(value.data(), int(value.size())));
}
}
bool accepts(const Control& c, const Value& v)
{
    if (c.kind == Kind::Toggle)
        return std::holds_alternative<bool>(v);
    if (c.kind == Kind::Slider) {
        auto n = std::get_if<int32_t>(&v);
        return n && *n >= c.minimum && *n <= c.maximum;
    }
    auto id = std::get_if<std::string>(&v);
    return id
        && std::any_of(c.choices.begin(), c.choices.end(), [&](const auto& choice) { return choice.id == *id; });
}
std::optional<std::string> encodeRequest(const Request& r)
{
    if (r.id < 1 || !validText(r.locale, 80) || !token(r.view, true))
        return { };
    Json o(json_object_new_object(), json_object_put);
    json_object_object_add(o.get(), "id", json_object_new_int64(r.id));
    json_object_object_add(o.get(), "v", json_object_new_int(protocolVersion));
    add(o.get(), "locale", r.locale);
    if (!r.view.empty())
        add(o.get(), "view", r.view);
    switch (r.method) {
    case Method::Page:
        add(o.get(), "method", "GetPage");
        break;
    case Method::List:
        if (!token(r.filter, true) || !validText(r.query, 512, true) || r.offset < 0 || r.limit < 1
            || r.limit > 32)
            return { };
        add(o.get(), "method", "List");
        add(o.get(), "filter", r.filter);
        add(o.get(), "query", r.query);
        json_object_object_add(o.get(), "offset", json_object_new_int(r.offset));
        json_object_object_add(o.get(), "limit", json_object_new_int(r.limit));
        break;
    case Method::Set:
        if (!r.allowControls || !r.declared || !token(r.control) || r.declared->id != r.control
            || !accepts(*r.declared, r.value))
            return { };
        add(o.get(), "method", "SetValue");
        add(o.get(), "control", r.control);
        if (auto b = std::get_if<bool>(&r.value))
            json_object_object_add(o.get(), "value", json_object_new_boolean(*b));
        else if (auto n = std::get_if<int32_t>(&r.value))
            json_object_object_add(o.get(), "value", json_object_new_int(*n));
        else
            add(o.get(), "value", std::get<std::string>(r.value));
        break;
    case Method::Details:
        if (!validText(r.item, 1024))
            return { };
        add(o.get(), "method", "Details");
        add(o.get(), "item", r.item);
        break;
    }
    return json_object_to_json_string_ext(o.get(), JSON_C_TO_STRING_PLAIN);
}
std::optional<Reply> parseReply(std::string_view data, const Request& r)
{
    if (data.empty() || data.size() >= maxFrame || data.find('\0') != data.npos || data.find('\n') != data.npos)
        return { };
    std::unique_ptr<json_tokener, decltype(&json_tokener_free)> parser(json_tokener_new_ex(12), json_tokener_free);
    if (!parser)
        return { };
    json_tokener_set_flags(parser.get(), JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    Json v(json_tokener_parse_ex(parser.get(), data.data(), int(data.size())), json_object_put);
    J* o = v.get();
    std::string status;
    if (!o || !json_object_is_type(o, json_type_object)
        || json_tokener_get_error(parser.get()) != json_tokener_success
        || json_tokener_get_parse_end(parser.get()) != data.size() || !detail::uniqueJsonKeys(data)
        || !integer(get(o, "id"), r.id) || !integer(get(o, "v"), protocolVersion) || !txt(o, "status", status, 8))
        return { };
    Reply out;
    if (!txt(o, "message", out.message, 1024, true))
        return { };
    if (status == "error") {
        if (!only(o, { "id", "v", "status", "message" }))
            return { };
        return out;
    }
    if (status == "ok")
        out.status = Status::Ok;
    else if (status == "partial")
        out.status = Status::Partial;
    else
        return { };
    switch (r.method) {
    case Method::Page: {
        if (!only(o, { "id", "v", "status", "message", "filters", "views", "sections" }))
            return { };
        J *f = nullptr, *layout = nullptr;
        out.collection = json_object_object_get_ex(o, "filters", &f);
        if (out.collection && !choices(f, 64, out.filters))
            return { };
        if (json_object_object_get_ex(o, "sections", &layout)
            && (!r.allowControls || !sections(layout, out.sections)))
            return { };
        if (!out.collection && out.sections.empty())
            return { };
        J* views = nullptr;
        if (json_object_object_get_ex(o, "views", &views) && !choices(views, 8, out.views))
            return { };
        if (!r.view.empty()
            && std::none_of(out.views.begin(), out.views.end(), [&](const auto& c) { return c.id == r.view; }))
            return { };
        break;
    }
    case Method::List: {
        std::set<std::string> ids;
        if (!only(o, { "id", "v", "status", "message", "rows", "more" })
            || !json_object_is_type(get(o, "more"), json_type_boolean)
            || !each(get(o, "rows"), std::min(32, std::max(0, r.limit)), [&](J* item) {
                   Row row;
                   if (!only(item, { "id", "title", "subtitle" }) || !txt(item, "id", row.id, 1024)
                       || !ids.insert(row.id).second || !txt(item, "title", row.title, 256)
                       || !txt(item, "subtitle", row.subtitle, 1024, true))
                       return false;
                   out.rows.push_back(std::move(row));
                   return true;
               }))
            return { };
        out.more = json_object_get_boolean(get(o, "more"));
        if (out.more && out.rows.empty())
            return { };
        break;
    }
    case Method::Set: {
        Value value;
        if (out.status != Status::Ok || !r.allowControls || !r.declared || r.control != r.declared->id
            || !only(o, { "id", "v", "status", "message", "value" })
            || !readValue(get(o, "value"), *r.declared, value))
            return { };
        out.value = std::move(value);
        break;
    }
    case Method::Details:
        if (!only(o, { "id", "v", "status", "message", "title", "fields" }) || !txt(o, "title", out.title, 256)
            || !each(get(o, "fields"), 64, [&](J* item) {
                   Field f;
                   if (!only(item, { "label", "value" }) || !txt(item, "label", f.label, 256)
                       || !txt(item, "value", f.value, 1024))
                       return false;
                   out.fields.push_back(std::move(f));
                   return true;
               }))
            return { };
        break;
    }
    return out;
}
}
