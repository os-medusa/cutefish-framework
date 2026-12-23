// SPDX-License-Identifier: BSD-3-Clause

#include "json_keys.h"
#include <CutefishSettingsModules/Manifest.h>
#include <CutefishSettingsModules/Protocol.h>
#include <vector>

#include <algorithm>
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#include <json-c/json.h>

namespace cutefish::csm {
namespace {

constexpr size_t kMaxFileSize = 64 * 1024;
constexpr size_t kMaxLocales = 64;
constexpr size_t kMaxKeywords = 24;
constexpr size_t kMaxLabel = 256;

using Json = json_object;

Json* get(Json* object, const char* key)
{
    if (!json_object_is_type(object, json_type_object))
        return nullptr;
    Json* value = nullptr;
    return json_object_object_get_ex(object, key, &value) ? value : nullptr;
}

bool hasOnly(Json* object, std::initializer_list<std::string_view> keys)
{
    if (!json_object_is_type(object, json_type_object))
        return false;
    json_object_object_foreach(object, key, value)
    {
        (void)value;
        if (std::find(keys.begin(), keys.end(), std::string_view(key)) == keys.end())
            return false;
    }
    return true;
}

bool array(Json* value, size_t min, size_t max)
{
    return json_object_is_type(value, json_type_array) && json_object_array_length(value) >= min
        && json_object_array_length(value) <= max;
}

bool alpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool alnum(char c) { return alpha(c) || digit(c); }

// All strings are validated as UTF-8 by the tokenizer; reject NUL and ASCII
// control characters too. They have no place in labels or property values.
bool string(Json* value, std::string& result, size_t max = kMaxLabel)
{
    if (!json_object_is_type(value, json_type_string))
        return false;
    const std::string_view text(json_object_get_string(value), size_t(json_object_get_string_len(value)));
    if (!validText(text, max))
        return false;
    result = text;
    return true;
}

bool member(std::string_view name)
{
    return !name.empty() && name.size() <= 80 && (alpha(name[0]) || name[0] == '_')
        && std::all_of(name.begin(), name.end(), [](char c) { return alnum(c) || c == '_'; });
}

bool applicationId(std::string_view id)
{
    if (id.size() > 160)
        return false;
    size_t segments = 0;
    for (size_t start = 0;;) {
        const size_t dot = id.find('.', start);
        const std::string_view segment = id.substr(start, dot == std::string_view::npos ? dot : dot - start);
        if (!member(segment) || !alpha(segment.front()))
            return false;
        ++segments;
        if (dot == std::string_view::npos)
            break;
        start = dot + 1;
    }
    if (segments < 3)
        return false;
    std::string lower(id);
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; });
    // The desktop's and D-Bus daemon's own service names are not external
    // application namespaces, even under alternate spellings of their case.
    for (auto prefix : { "org.freedesktop.", "org.cutefish.", "com.cutefish.", "io.cutefish.", "org.dbus." }) {
        if (lower.starts_with(prefix))
            return false;
    }
    return true;
}

bool iconName(std::string_view value)
{
    return !value.empty() && value.size() <= 80 && alnum(value.front())
        && std::all_of(value.begin(), value.end(), [](char c) { return alnum(c) || c == '-' || c == '_'; });
}

std::string normalizeLocale(std::string locale)
{
    if (auto pos = locale.find_first_of(".@"); pos != std::string::npos)
        locale.resize(pos);
    std::transform(locale.begin(), locale.end(), locale.begin(), [](char c) {
        if (c == '-')
            return '_';
        return char(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
    });
    return locale;
}

bool localeKey(std::string_view key)
{
    if (key.empty() || key.size() > 40 || !alpha(key.front()))
        return false;
    return std::all_of(key.begin(), key.end(), [](char c) { return alnum(c) || c == '_' || c == '-'; });
}

bool localized(Json* value, const std::string& locale, std::string& result)
{
    if (json_object_is_type(value, json_type_string))
        return string(value, result);
    if (!json_object_is_type(value, json_type_object) || size_t(json_object_object_length(value)) > kMaxLocales
        || !string(get(value, "default"), result))
        return false;
    std::set<std::string> seen;
    std::string best;
    size_t bestLength = 0;
    json_object_object_foreach(value, key, translation)
    {
        if (std::string_view(key) == "default")
            continue;
        std::string text;
        const std::string normalized = normalizeLocale(key);
        if (!localeKey(key) || normalized == "default" || !seen.insert(normalized).second
            || !string(translation, text))
            return false;
        // Match exact locale, then successively less specific language tags.
        if ((locale == normalized || locale.starts_with(normalized + "_")) && normalized.size() > bestLength) {
            bestLength = normalized.size();
            best = std::move(text);
        }
    }
    if (bestLength)
        result = std::move(best);
    return true;
}

std::optional<Manifest> readManifest(Json* root, const std::string& id, const std::string& locale)
{
    Manifest result;
    Json* version = get(root, "version");
    std::string kind;
    if (!json_object_is_type(version, json_type_int) || json_object_get_int64(version) != manifestVersion
        || !hasOnly(root, { "version", "kind", "id", "title", "icon", "category", "keywords", "capabilities" })
        || !string(get(root, "kind"), kind, 16) || kind != "managed" || !string(get(root, "id"), result.id, 160)
        || result.id != id || !localized(get(root, "title"), locale, result.title)
        || !localized(get(root, "category"), locale, result.category)
        || !string(get(root, "icon"), result.icon, 80) || !iconName(result.icon))
        return std::nullopt;
    Json* caps = nullptr;
    if (json_object_object_get_ex(root, "capabilities", &caps)) {
        if (!array(caps, 0, 1))
            return std::nullopt;
        if (json_object_array_length(caps)) {
            std::string cap;
            if (!string(json_object_array_get_idx(caps, 0), cap, 16) || cap != "controls")
                return std::nullopt;
            result.controls = true;
        }
    }
    Json* keywords = nullptr;
    if (json_object_object_get_ex(root, "keywords", &keywords)) {
        if (!array(keywords, 0, kMaxKeywords))
            return std::nullopt;
        for (size_t i = 0; i < json_object_array_length(keywords); ++i) {
            std::string term;
            if (!localized(json_object_array_get_idx(keywords, i), locale, term))
                return std::nullopt;
            if (!result.keywords.empty())
                result.keywords += ", ";
            result.keywords += term;
        }
    }
    return result;
}

// The JSON parser validates grammar and decodes values, but json-c normally
// accepts repeated members and replaces earlier values. Reject them instead;
// schema member and locale names are ASCII and never need JSON escapes.
// This pass is performed only on syntactically valid JSON.
bool uniqueKeys(std::string_view data)
{
    struct Frame {
        bool object, expectsKey;
        std::set<std::string_view> keys;
    };
    std::vector<Frame> stack;
    for (size_t i = 0; i < data.size(); ++i) {
        char c = data[i];
        if (c == '{' || c == '[') {
            stack.push_back({ c == '{', c == '{', { } });
        } else if (c == '}' || c == ']') {
            if (stack.empty())
                return false;
            stack.pop_back();
        } else if (c == ',' && !stack.empty()) {
            stack.back().expectsKey = stack.back().object;
        } else if (c == '"') {
            const size_t start = i + 1;
            bool escaped = false;
            while (++i < data.size() && data[i] != '"') {
                if (data[i] == '\\') {
                    escaped = true;
                    ++i;
                }
            }
            if (i >= data.size())
                return false;
            if (!stack.empty() && stack.back().expectsKey) {
                auto& frame = stack.back();
                frame.expectsKey = false;
                if (escaped || !frame.keys.insert(data.substr(start, i - start)).second)
                    return false;
            }
        }
    }
    return stack.empty();
}

std::optional<Manifest> load(int directory, const std::string& filename, const std::string& locale)
{
    // Use the opened directory and an O_NOFOLLOW file descriptor to avoid a
    // path race. O_NONBLOCK prevents waiting for a substituted FIFO or device.
    struct stat info { };
    if (fstatat(directory, filename.c_str(), &info, AT_SYMLINK_NOFOLLOW) < 0 || !S_ISREG(info.st_mode))
        return std::nullopt;
    const int fd = openat(directory, filename.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return std::nullopt;
    if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode) || info.st_size <= 0
        || info.st_size > static_cast<off_t>(kMaxFileSize)) {
        close(fd);
        return std::nullopt;
    }
    std::string data;
    data.reserve(size_t(info.st_size));
    std::array<char, 4096> buffer;
    while (true) {
        const ssize_t count = read(fd, buffer.data(), std::min(buffer.size(), kMaxFileSize + 1 - data.size()));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0 || data.size() + size_t(count) > kMaxFileSize) {
            close(fd);
            if (count != 0)
                return std::nullopt;
            break;
        }
        data.append(buffer.data(), size_t(count));
    }
    std::unique_ptr<json_tokener, decltype(&json_tokener_free)> parser(json_tokener_new_ex(20), json_tokener_free);
    if (!parser)
        return std::nullopt;
    json_tokener_set_flags(parser.get(), JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
    std::unique_ptr<Json, decltype(&json_object_put)> object(
        json_tokener_parse_ex(parser.get(), data.data(), int(data.size())), json_object_put);
    if (!object || json_tokener_get_error(parser.get()) != json_tokener_success
        || json_tokener_get_parse_end(parser.get()) != data.size() || !uniqueKeys(data))
        return std::nullopt;
    return readManifest(object.get(), filename.substr(0, filename.size() - 5), locale);
}

} // namespace

bool validModuleId(const std::string& id) { return applicationId(id); }

std::optional<Manifest> readManifestFile(int directory, const std::string& file, const std::string& locale)
{
    if (directory < 0 || !file.ends_with(".json") || !validModuleId(file.substr(0, file.size() - 5)))
        return std::nullopt;
    return load(directory, file, normalizeLocale(locale));
}

bool validateManagedManifest(const std::string& path)
{
    const auto pos = path.rfind('/');
    const auto file = path.substr(pos == path.npos ? 0 : pos + 1);
    const auto directory = pos == path.npos ? "." : pos == 0 ? "/" : path.substr(0, pos);
    if (directory.find('\0') != std::string::npos)
        return false;
    const int fd = open(directory.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY);
    if (fd < 0)
        return false;
    auto manifest = readManifestFile(fd, file, "C");
    close(fd);
    return manifest.has_value();
}

bool detail::uniqueJsonKeys(std::string_view data) { return uniqueKeys(data); }
} // namespace cutefish::csm
