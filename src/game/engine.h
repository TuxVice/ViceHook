// Engine functions and globals ViceHook calls or reads that are not natives, found by byte pattern in the game image,
// as upstream's patterns.cpp. Only those the Linux port uses are here.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>

enum EnginePattern {
    P_PIN,
    P_UNPIN,
    P_PED_POOL,
    P_VEHICLE_POOL,
    P_OBJECT_POOL,
    P_ENTITY_HANDLE,
    P_UI_APP_OPEN,
    P_PAUSED_SCRIPT,
    P_PAUSED_SCREEN,
    P_PAUSE_REQUEST,
    P_LOADING_SCREEN,
    P_COUNT
};

/** where a pattern led, 0 when it wasn't found once */
uintptr_t pattern(EnginePattern p);

/**
 * why a feature is off
 *
 * @param need the patterns it needs
 *
 * @returns {std::string} "" when every one was found, else a line for the log
 */
std::string patternNeed(std::initializer_list<EnginePattern> need);

/** one of the game builds ViceHook knows */
struct BuildInfo {
    uint32_t timestamp;
    const char* name;
};

/** this game's row, or null for a build ViceHook doesn't know */
const BuildInfo* knownBuild();
