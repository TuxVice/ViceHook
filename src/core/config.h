// .ini files and mod logs on disk (configGet..., configSet, modLog): a file is read on its first use and again when
// it changes on disk; changes and log lines are written by one worker thread, so no game thread waits for the disk.
#pragma once
#include <optional>
#include <string>

namespace vh::config {

/** start the worker */
void start();

/** write everything that waits, then stop the worker */
void stop();

/**
 * a key's value in an .ini file
 *
 * @param path the file's full path
 * @param section the section, "" for the part before the first one
 * @param key the key
 *
 * @returns {std::optional<std::string>} the value, or none
 */
std::optional<std::string> get(const std::string& path, const std::string& section, const std::string& key);

/** set or take out a key; saved soon after. false for what an .ini can't hold */
bool set(const std::string& path, const std::string& section, const std::string& key, const std::string* value);

/** goes up each time a change made outside the game is read */
int version(const std::string& path);

/** a line with the date and time at the end of a log file, written soon after. false when too much waits */
bool log(const std::string& path, const std::string& text);

/** ViceHook.ini's path */
std::string hookIni();

}  // namespace vh::config
