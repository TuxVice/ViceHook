// ViceHook.log. The lines themselves go through vhLog (core/vicehook.h).
#pragma once
#include <string>

namespace vh::log {

/** open ViceHook.log afresh and write its first line */
void start();

/** close it, at shutdown */
void stop();

/** ViceHook.log's full path */
std::string logPath();

}  // namespace vh::log
