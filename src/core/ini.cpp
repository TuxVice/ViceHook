#include "core/ini.h"

#include "core/strings.h"

#include <cerrno>
#include <cstdlib>
#include <vector>

namespace vh::ini {

namespace {

struct Line {
    size_t start, end;  // the line's bytes, without its line break
};

std::vector<Line> lines(const std::string& text) {
    std::vector<Line> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        out.push_back({at, nl});
        at = nl + 1;
    }
    return out;
}

/** a line that names a section: its name, else none */
std::optional<std::string_view> sectionOf(std::string_view line) {
    line = trim(line);
    if (line.size() < 2 || line.front() != '[') return std::nullopt;
    const size_t close = line.find(']');
    if (close == std::string_view::npos) return std::nullopt;
    return trim(line.substr(1, close - 1));
}

/** a key=value line: its key, else none */
std::optional<std::string_view> keyOf(std::string_view line) {
    const std::string_view t = trim(line);
    if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') return std::nullopt;
    const size_t eq = line.find('=');
    if (eq == std::string_view::npos) return std::nullopt;
    return trim(line.substr(0, eq));
}

std::string valueOf(std::string_view line) {
    std::string_view v = line.substr(line.find('=') + 1);
    // a ; after a space or a tab starts a comment
    for (size_t i = 1; i < v.size(); i++)
        if (v[i] == ';' && (v[i - 1] == ' ' || v[i - 1] == '\t')) {
            v = v.substr(0, i);
            break;
        }
    return std::string(trim(v));
}

}  // namespace

std::optional<std::string> Text::get(std::string_view section, std::string_view key) const {
    bool in = section.empty();
    for (const Line& l : lines(text_)) {
        const std::string_view line(text_.data() + l.start, l.end - l.start);
        if (auto s = sectionOf(line)) {
            in = iequals(*s, section);
            continue;
        }
        if (!in) continue;
        if (auto k = keyOf(line); k && iequals(*k, key)) return valueOf(line);
    }
    return std::nullopt;
}

bool Text::validName(std::string_view name, bool section) {
    if (trim(name) != name || name.find_first_of("\r\n") != std::string_view::npos) return false;
    if (section) return name.find(']') == std::string_view::npos;
    return !name.empty() && name.find('=') == std::string_view::npos && name[0] != ';' && name[0] != '#' && name[0] != '[';
}

bool Text::validValue(std::string_view value) {
    if (value.find_first_of("\r\n") != std::string_view::npos) return false;
    for (size_t i = 1; i < value.size(); i++)
        if (value[i] == ';' && (value[i - 1] == ' ' || value[i - 1] == '\t')) return false;
    return true;
}

bool Text::set(std::string_view section, std::string_view key, const std::string* value) {
    if (!validName(section, true) || !validName(key, false) || (value && !validValue(*value))) return false;
    const std::string newLine = value ? std::string(key) + "=" + *value : "";
    const auto all = lines(text_);
    bool in = section.empty(), found = section.empty();
    size_t insertAt = section.empty() ? 0 : std::string::npos;  // after the section's last key or header
    for (const Line& l : all) {
        const std::string_view line(text_.data() + l.start, l.end - l.start);
        if (auto s = sectionOf(line)) {
            if (in && !section.empty()) break;  // the section ended: add the key at its end
            in = iequals(*s, section);
            if (in) found = true, insertAt = l.end;
            if (section.empty()) break;  // the part before the first section ended
            continue;
        }
        if (!in) continue;
        if (auto k = keyOf(line); k && iequals(*k, key)) {
            const bool cr = l.end > l.start && text_[l.end - 1] == '\r';
            if (value) {
                text_.replace(l.start, l.end - l.start - (cr ? 1 : 0), newLine);
            } else {
                const size_t to = l.end < text_.size() ? l.end + 1 : l.end;
                text_.erase(l.start, to - l.start);
            }
            return true;
        }
        if (!trim(line).empty()) insertAt = l.end;
    }
    if (!value) return true;
    if (!found) {
        if (!text_.empty() && text_.back() != '\n') text_ += '\n';
        if (!text_.empty()) text_ += '\n';
        text_ += "[" + std::string(section) + "]\n" + newLine + "\n";
        return true;
    }
    if (insertAt == 0 && section.empty()) {
        text_.insert(0, newLine + "\n");
        return true;
    }
    if (insertAt >= text_.size()) {
        if (!text_.empty() && text_.back() != '\n') text_ += '\n';
        text_ += newLine + "\n";
    } else {
        text_.insert(insertAt + 1, newLine + "\n");
    }
    return true;
}

std::optional<long long> toInt(std::string_view s) {
    const std::string t(trim(s));
    if (t.empty()) return std::nullopt;
    errno = 0;
    char* end = nullptr;
    const bool hex = t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X');
    const long long v = hex ? static_cast<long long>(strtoull(t.c_str() + 2, &end, 16)) : strtoll(t.c_str(), &end, 10);
    if (errno || !end || *end) return std::nullopt;
    return v;
}

std::optional<double> toFloat(std::string_view s) {
    const std::string t(trim(s));
    if (t.empty() || t.find(',') != std::string::npos) return std::nullopt;
    errno = 0;
    char* end = nullptr;
    // strtod follows the C locale, which is the game's own ("C"): a point on every PC
    const double v = strtod(t.c_str(), &end);
    if (errno || !end || *end) return std::nullopt;
    return v;
}

std::optional<bool> toBool(std::string_view s) {
    const std::string t = lower(trim(s));
    if (t == "1" || t == "true" || t == "on" || t == "yes") return true;
    if (t == "0" || t == "false" || t == "off" || t == "no") return false;
    return std::nullopt;
}

}  // namespace vh::ini
