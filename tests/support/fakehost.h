// A stand-in for PengVIn: the host table with what ViceHook asks of it, fibers on ucontext, a handful of natives, and
// an overlay surface that counts what is drawn. Everything runs on the test's one thread, which is the "script thread".
#pragma once
#include <pengvin/pengvin_mod.h>

#include <cstdint>
#include <string>
#include <vector>

namespace fake {

/** what the overlay surface was asked to draw in one frame */
struct Drawn {
    int rects = 0, lines = 0, meshes = 0, meshVertices = 0, gradients = 0, clips = 0, canvasesMade = 0, canvasDraws = 0,
        uploads = 0;
};

/**
 * the host table for a mod in MODDIR, with its data folder inside it
 *
 * @param modDir the package folder
 *
 * @returns {const pengvin_host_api_t*} the table, alive until the process ends
 */
const pengvin_host_api_t* host(const std::string& modDir);

/** run one frame: the mod's tick, then every fiber that is due */
void tick(const pengvin_mod_callbacks_t& cb);

/** one overlay frame of W x H pixels, and what it drew */
Drawn overlay(const pengvin_mod_callbacks_t& cb, float w, float h);

/** every line the mod logged through the host */
const std::vector<std::string>& logged();

/** toasts the mod showed */
const std::vector<std::string>& toasts();

/** fibers alive now */
int fibersAlive();

}  // namespace fake
