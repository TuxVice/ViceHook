// The game's native handlers in the running game (game/handlers.h finds them): for the features upstream builds by
// reading a handler's code, which PengVIn's natives.invoke has no use for.
#pragma once
#include "game/handlers.h"

#include <cstdint>
#include <functional>
#include <unordered_map>

/**
 *
 * where a native's handler is in the game, found on the first call
 *
 * @param id the native's 64-bit id
 *
 * @returns {uintptr_t} its address, 0 when no one function names it
 */
uintptr_t nativeHandler(uint64_t id);

/**
 *
 * the game image in memory, with its handlers
 *
 * @param fn given the image and the handlers' RVAs by id, under the fault guard; its answer is passed on
 *
 * @returns {bool} false when the image can't be read, or FN said false or faulted
 */
bool withLiveImage(const std::function<bool(const vh::handlers::Image&, const std::unordered_map<uint64_t, uint32_t>&)>& fn);

/**
 *
 * the game's exe file, laid out as the loader lays out the image: for code another mod or PengVIn changed in memory.
 * the file must be this image's (the same time stamp and size). it is read for this one call and let go after
 *
 * @param fn given the file's image and its handlers' RVAs by id; its answer is passed on
 *
 * @returns {bool} false when no exe in the title's folder is this image's, or FN said false
 */
bool withFileImage(const std::function<bool(const vh::handlers::Image&, const std::unordered_map<uint64_t, uint32_t>&)>& fn);
