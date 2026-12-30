// The exports the Linux port doesn't have yet (exports/unsupported.cpp).
#pragma once

/**
 * an export is one of the stubs
 *
 * @param name its name
 *
 * @returns {bool} it does nothing on Linux yet
 */
bool exportUnsupported(const char* name);
