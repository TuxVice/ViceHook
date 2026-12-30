#include "host/host.h"

namespace vh::host {

const pengvin_host_api_t* api = nullptr;

bool has(size_t offset) { return api && api->size > offset; }

namespace {

/** a guarded call's function and argument, as the host's one uintptr_t */
struct Call {
    void (*fn)(void*);
    void* arg;
};

void callOf(uintptr_t p) {
    const auto* c = reinterpret_cast<const Call*>(p);
    c->fn(c->arg);
}

}  // namespace

bool guarded(void (*fn)(void*), void* arg, uint32_t* signal) {
    uint32_t sig = 0;
    uintptr_t addr = 0;
    const Call call{fn, arg};
    const bool ok = api->memory_ext.run_guarded(api->memory_ext.ctx, callOf, reinterpret_cast<uintptr_t>(&call), &sig, &addr);
    if (signal) *signal = ok ? 0 : sig;
    return ok;
}

bool read(uintptr_t from, void* to, size_t n) {
    return n == 0 || (from >= 0x10000 && api->memory.read(from, static_cast<uint8_t*>(to), n));
}

bool write(uintptr_t to, const void* from, size_t n) {
    return n == 0 || (to >= 0x10000 && api->memory.write(to, static_cast<const uint8_t*>(from), n));
}

uintptr_t tlsBlock() { return api->memory.title_tls_block(); }

uintptr_t gameBase() { return api->title_base; }

size_t gameSize() { return api->title_image_size; }

bool onScriptThread() { return api->natives.on_script_thread(); }

void log(pengvin_log_level_t level, std::string_view text) { api->log(api->ctx, level, utf8(text)); }

}  // namespace vh::host
