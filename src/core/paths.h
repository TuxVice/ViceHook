// Where ViceHook's files are: its package folder in PengVIn's mods folder, and the data folder PengVIn gives it.
#pragma once
#include <string>
#include <string_view>

namespace vh::paths {

/** read the folders from the host table: once, in the entry */
void start();

/** ViceHook's own folder: the package folder with mod.toml, libViceHook.so, ViceHook.ini and ViceHook.log */
const std::string& dir();

/** PengVIn's data folder for ViceHook (copies of plugins, caches) */
const std::string& data();

/** the folder the plugins load from */
std::string plugins();

/** the bundled fonts */
std::string fonts();

/**
 * a path relative to ViceHook's folder unless it is absolute
 *
 * @param path a UTF-8 path, '\\' taken as '/'
 *
 * @returns {std::string} the full path
 */
std::string resolve(std::string_view path);

/** the file name at the end of a path */
std::string fileName(std::string_view path);

}  // namespace vh::paths
