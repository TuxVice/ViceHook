#include "core/ini.h"

#include "support/check.h"

#include <string>

int main() {
    using vh::ini::Text;

    // reading: any case, comments and spaces left out
    Text t("; a comment\n[Keys]\nreload_key = Insert ; the reload\nconsole_key=0xC0\n\n[other]\nreload_key=F5\n");
    CHECK(t.get("keys", "RELOAD_KEY") == std::string("Insert"));
    CHECK(t.get("keys", "console_key") == std::string("0xC0"));
    CHECK(t.get("other", "reload_key") == std::string("F5"));
    CHECK(!t.get("keys", "missing"));
    CHECK(!t.get("nowhere", "reload_key"));

    // a change touches its own line alone
    const std::string value = "F6";
    CHECK(t.set("keys", "reload_key", &value));
    CHECK(t.get("keys", "reload_key") == std::string("F6"));
    CHECK(t.text().find("; a comment") == 0);
    CHECK(t.get("other", "reload_key") == std::string("F5"));

    // a new key and a new section
    const std::string on = "1";
    CHECK(t.set("keys", "fresh", &on));
    CHECK(t.get("keys", "fresh") == std::string("1"));
    CHECK(t.set("new", "key", &on));
    CHECK(t.get("new", "key") == std::string("1"));

    // taking a key away
    CHECK(t.set("keys", "fresh", nullptr));
    CHECK(!t.get("keys", "fresh"));

    // names and values that can't be kept
    const std::string bad = "two\nlines";
    CHECK(!t.set("keys", "k", &bad));
    CHECK(!Text::validName("a]b", true));
    CHECK(!Text::validName("a=b", false));

    // numbers and switches
    CHECK(vh::ini::toInt(" 42 ") == 42LL);
    CHECK(vh::ini::toInt("0x1F") == 31LL);
    CHECK(!vh::ini::toInt("4x"));
    CHECK(vh::ini::toFloat("1.5") == 1.5);
    CHECK(vh::ini::toBool("On") == true);
    CHECK(vh::ini::toBool("no") == false);
    CHECK(!vh::ini::toBool("maybe"));
    RESULT();
}
