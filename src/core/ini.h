// An .ini file's text, read and changed in place: [section] lines and key=value lines, names in any case, a ; or #
// at a line's start or a ; after a space starting a comment. A change touches one line only, so comments, order and
// the other keys stay as they were.
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace vh::ini {

class Text {
public:
    Text() = default;
    explicit Text(std::string text) : text_(std::move(text)) {}

    /**
     * a key's value
     *
     * @param section the section's name, "" for the part before the first section
     * @param key the key's name
     *
     * @returns {std::optional<std::string>} the value, trimmed and without its comment, or none
     */
    std::optional<std::string> get(std::string_view section, std::string_view key) const;

    /**
     * set a key, adding it (and its section) when it isn't there
     *
     * @param section the section's name, "" for the part before the first section
     * @param key the key's name
     * @param value the new value, null to take the key out
     *
     * @returns {bool} false for a name or value an .ini can't hold
     */
    bool set(std::string_view section, std::string_view key, const std::string* value);

    const std::string& text() const { return text_; }

    /** a section or key name an .ini can hold */
    static bool validName(std::string_view name, bool section);

    /** a value an .ini can hold: one line, and no ; after a space (it would read as a comment) */
    static bool validValue(std::string_view value);

private:
    std::string text_;
};

/** a whole number, 0x hex too */
std::optional<long long> toInt(std::string_view s);

/** a decimal number with a point */
std::optional<double> toFloat(std::string_view s);

/** 1/0, true/false, on/off, yes/no */
std::optional<bool> toBool(std::string_view s);

}  // namespace vh::ini
