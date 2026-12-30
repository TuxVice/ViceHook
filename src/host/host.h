// The PengVIn host: the table PengVIn hands the mod in pengvin_mod_entry, and the few things built on it that every
// other part uses (guarded calls, the game's TLS block, UTF-8 views).
#pragma once
#include <pengvin/pengvin_mod.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace vh::host {

/** the host table, set once in the entry before anything else runs */
extern const pengvin_host_api_t* api;

/** the oldest host this build runs on: abi 1.6, the first with detours, the session and the keyboard table */
constexpr size_t kMinHostSize = offsetof(pengvin_host_api_t, phone);

/**
 * whether the host's table reaches a field
 *
 * @param offset the field's offset in pengvin_host_api_t
 *
 * @returns {bool} the host is new enough to have it
 */
bool has(size_t offset);

/** a borrowed view of a string for the host */
inline pengvin_utf8_t utf8(std::string_view s) { return {reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }

/** a host string as a std::string */
inline std::string str(pengvin_utf8_t u) { return u.data ? std::string(reinterpret_cast<const char*>(u.data), u.len) : std::string(); }

/**
 * run a function under the host's fault guard, as __try does on windows
 *
 * a fault leaves the function where it was, so it must hold nothing that needs a destructor
 *
 * @param fn the function
 * @param arg its argument
 * @param signal the signal when it faulted, may be null
 *
 * @returns {bool} it ran to its end
 */
bool guarded(void (*fn)(void*), void* arg, uint32_t* signal = nullptr);

/**
 * run a callable under the host's fault guard
 *
 * @param f the callable, it must hold nothing that needs a destructor
 *
 * @returns {bool} it ran to its end
 */
template <typename F>
bool guard(F&& f) {
    return guarded([](void* p) { (*static_cast<F*>(p))(); }, &f);
}

/**
 * call a game function with the win64 convention, under the fault guard
 *
 * @param at the function's address
 * @param out where its result goes, may be null
 * @param args its arguments
 *
 * @returns {bool} it returned
 */
template <typename R, typename... A>
bool gameCall(uintptr_t at, R* out, A... args) {
    typedef R(__attribute__((ms_abi)) * Fn)(A...);
    const auto fn = reinterpret_cast<Fn>(at);
    return at && guard([&] {
               R r = fn(args...);
               if (out) *out = r;
           });
}

/** the same for a game function with no result */
template <typename... A>
bool gameCallVoid(uintptr_t at, A... args) {
    typedef void(__attribute__((ms_abi)) * Fn)(A...);
    const auto fn = reinterpret_cast<Fn>(at);
    return at && guard([&] { fn(args...); });
}

/**
 * copy memory that may not be there
 *
 * @param from where to read
 * @param to where the bytes go
 * @param n how many
 *
 * @returns {bool} all of them were read
 */
bool read(uintptr_t from, void* to, size_t n);

/**
 * write memory that may not be there
 *
 * @param to where to write
 * @param from the bytes
 * @param n how many
 *
 * @returns {bool} all of them were written
 */
bool write(uintptr_t to, const void* from, size_t n);

/** the game's static TLS block of this thread, what gs:[0x58] holds on windows; 0 off the game's threads */
uintptr_t tlsBlock();

/** the game's executable in memory */
uintptr_t gameBase();
size_t gameSize();

/** the call runs on the game's script thread: a script, the tick, a keyboard handler */
bool onScriptThread();

/**
 * a line in PengVIn's log for this mod
 *
 * @param level PENGVIN_LOG_*
 * @param text the line
 */
void log(pengvin_log_level_t level, std::string_view text);

}  // namespace vh::host
