// Keyboard, pad and mouse (docs/PLUGINS.md "Keyboard and pad"). PengVIn hands key and pad events to the mod on its
// input thread; they are queued and given to the keyboard handlers on the script thread at the start of the next tick,
// as on Windows. Pad buttons reach the handlers too, as VK_GAMEPAD_* keys (PengVIn's pad keys). The pad holds of
// holdGamePad are cut from the pad in PengVIn's on_gamepad, before the game reads it.
#include "core/config.h"
#include "core/ini.h"
#include "core/strings.h"
#include "core/vicehook.h"
#include "host/host.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

namespace {

// winuser.h's keys this file names
constexpr int VK_LBUTTON = 0x01, VK_RBUTTON = 0x02, VK_MBUTTON = 0x04, VK_XBUTTON1 = 0x05, VK_XBUTTON2 = 0x06;
constexpr int VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12, VK_INSERT = 0x2D, VK_OEM_3 = 0xC0;
constexpr int VK_GAMEPAD_FIRST = 0xC3, VK_GAMEPAD_LAST = 0xD2;

// XINPUT_GAMEPAD_* bits
constexpr uint32_t XI_DPAD_UP = 0x0001, XI_DPAD_DOWN = 0x0002, XI_DPAD_LEFT = 0x0004, XI_DPAD_RIGHT = 0x0008,
                   XI_START = 0x0010, XI_BACK = 0x0020, XI_LEFT_THUMB = 0x0040, XI_RIGHT_THUMB = 0x0080,
                   XI_LEFT_SHOULDER = 0x0100, XI_RIGHT_SHOULDER = 0x0200, XI_A = 0x1000, XI_B = 0x2000, XI_X = 0x4000,
                   XI_Y = 0x8000;
constexpr uint32_t kKnownPadMask = 0xF3FF | VH_PADMASK_LT | VH_PADMASK_RT | VH_PADMASK_LEFT_STICK | VH_PADMASK_RIGHT_STICK;

// PengVIn's pad bits and the XInput bit each stands for
constexpr std::array<std::pair<uint32_t, uint32_t>, 14> kPadBits{{
    {PENGVIN_PAD_DPAD_UP, XI_DPAD_UP}, {PENGVIN_PAD_DPAD_DOWN, XI_DPAD_DOWN}, {PENGVIN_PAD_DPAD_LEFT, XI_DPAD_LEFT},
    {PENGVIN_PAD_DPAD_RIGHT, XI_DPAD_RIGHT}, {PENGVIN_PAD_MENU, XI_START}, {PENGVIN_PAD_VIEW, XI_BACK},
    {PENGVIN_PAD_LEFT_THUMB, XI_LEFT_THUMB}, {PENGVIN_PAD_RIGHT_THUMB, XI_RIGHT_THUMB},
    {PENGVIN_PAD_LEFT_SHOULDER, XI_LEFT_SHOULDER}, {PENGVIN_PAD_RIGHT_SHOULDER, XI_RIGHT_SHOULDER},
    {PENGVIN_PAD_A, XI_A}, {PENGVIN_PAD_B, XI_B}, {PENGVIN_PAD_X, XI_X}, {PENGVIN_PAD_Y, XI_Y},
}};

struct KeyEvent {
    uint8_t vk;
    bool down;
    uint16_t repeats;
    uint8_t modifiers;
};

struct PadHold {
    HMODULE module;
    std::string owner;
    uint32_t mask;
    uint32_t frame;
};

std::mutex g_lock;  // everything below that isn't atomic
std::deque<KeyEvent> g_keys;
std::vector<KeyboardHandler> g_handlers;
std::array<pengvin_pad_t, 4> g_pads{};
std::array<bool, 4> g_padOn{};
std::vector<PadHold> g_holds;
int g_padKind;
std::array<bool, 256> g_dispatchDown{};  // the script thread's: what the handlers were told is down

std::atomic<uint32_t> g_frame{0};
std::atomic<int32_t> g_wheel{0};
std::atomic<uint32_t> g_blockedFrame[4];  // the frame each VH_BLOCK_* bit was last asked for
std::array<std::atomic<int>, VH_KEY_COUNT> g_hookKeys{};
std::atomic<uint64_t> g_hookKeysPassed{0};
const int kHookKeyDefaults[VH_KEY_COUNT] = {VK_OEM_3, VK_INSERT};
const char* const kHookKeyIni[VH_KEY_COUNT] = {"console_key", "reload_key"};

const pengvin_input_api_t& in() { return vh::host::api->input; }

uint32_t xinputOf(uint32_t pengvinButtons) {
    uint32_t out = 0;
    for (auto [pv, xi] : kPadBits)
        if (pengvinButtons & pv) out |= xi;
    return out;
}

uint32_t pengvinOf(uint32_t xinputButtons) {
    uint32_t out = 0;
    for (auto [pv, xi] : kPadBits)
        if (xinputButtons & xi) out |= pv;
    return out;
}

int16_t stick(float v) { return static_cast<int16_t>(std::clamp(v, -1.0f, 1.0f) * (v < 0 ? 32768.0f : 32767.0f)); }

/** every pad merged, as getPadState gives it */
VhPad mergedPad(bool* any) {
    VhPad out{};
    *any = false;
    std::lock_guard<std::mutex> lock(g_lock);
    for (size_t i = 0; i < g_pads.size(); i++) {
        if (!g_padOn[i]) continue;
        const pengvin_pad_t& p = g_pads[i];
        *any = true;
        out.buttons |= static_cast<WORD>(xinputOf(p.buttons));
        out.leftTrigger = std::max<BYTE>(out.leftTrigger, static_cast<BYTE>(std::clamp(p.left_trigger, 0.0f, 1.0f) * 255));
        out.rightTrigger = std::max<BYTE>(out.rightTrigger, static_cast<BYTE>(std::clamp(p.right_trigger, 0.0f, 1.0f) * 255));
        auto bigger = [](SHORT a, SHORT b) { return std::abs(b) > std::abs(a) ? b : a; };
        out.thumbLX = bigger(out.thumbLX, stick(p.left_x));
        out.thumbLY = bigger(out.thumbLY, stick(p.left_y));
        out.thumbRX = bigger(out.thumbRX, stick(p.right_x));
        out.thumbRY = bigger(out.thumbRY, stick(p.right_y));
    }
    return out;
}

/** a pad key (VK_GAMEPAD_*) is held on any pad */
bool padKeyDown(int vk) {
    bool any = false;
    const VhPad p = mergedPad(&any);
    if (!any) return false;
    switch (vk) {
        case 0xC3: return p.buttons & XI_A;
        case 0xC4: return p.buttons & XI_B;
        case 0xC5: return p.buttons & XI_X;
        case 0xC6: return p.buttons & XI_Y;
        case 0xC7: return p.buttons & XI_RIGHT_SHOULDER;
        case 0xC8: return p.buttons & XI_LEFT_SHOULDER;
        case 0xC9: return p.leftTrigger > 30;
        case 0xCA: return p.rightTrigger > 30;
        case 0xCB: return p.buttons & XI_DPAD_UP;
        case 0xCC: return p.buttons & XI_DPAD_DOWN;
        case 0xCD: return p.buttons & XI_DPAD_LEFT;
        case 0xCE: return p.buttons & XI_DPAD_RIGHT;
        case 0xCF: return p.buttons & XI_START;
        case 0xD0: return p.buttons & XI_BACK;
        case 0xD1: return p.buttons & XI_LEFT_THUMB;
        case 0xD2: return p.buttons & XI_RIGHT_THUMB;
        default: return false;
    }
}

bool hookKeysPassed() { return nowMs() < g_hookKeysPassed.load(); }

std::string keyText(int vk) {
    static const std::pair<int, const char*> kNames[] = {
        {0x08, "Backspace"}, {0x09, "Tab"}, {0x0D, "Enter"}, {0x13, "Pause"}, {0x14, "Caps Lock"}, {0x1B, "Esc"},
        {0x20, "Space"}, {0x21, "Page Up"}, {0x22, "Page Down"}, {0x23, "End"}, {0x24, "Home"}, {0x25, "Left"},
        {0x26, "Up"}, {0x27, "Right"}, {0x28, "Down"}, {0x2D, "Insert"}, {0x2E, "Delete"}, {0x6A, "Num *"},
        {0x6B, "Num +"}, {0x6D, "Num -"}, {0x6E, "Num ."}, {0x6F, "Num /"}, {0x90, "Num Lock"}, {0x91, "Scroll Lock"},
        {0xC0, "`"}, {0xBA, ";"}, {0xBB, "="}, {0xBC, ","}, {0xBD, "-"}, {0xBE, "."}, {0xBF, "/"}, {0xDB, "["},
        {0xDC, "\\"}, {0xDD, "]"}, {0xDE, "'"}};
    if (vk == 0) return "none";
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, static_cast<char>(vk));
    if (vk >= 0x60 && vk <= 0x69) return "Num " + std::to_string(vk - 0x60);
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x6F);
    for (auto [k, name] : kNames)
        if (k == vk) return name;
    char buf[8];
    snprintf(buf, sizeof(buf), "0x%02X", vk);
    return buf;
}

int keyFromText(const std::string& t) {
    if (t.empty()) return -1;
    if (vh::iequals(t, "none")) return 0;
    if (auto n = vh::ini::toInt(t)) return *n >= 0 && *n < 256 ? static_cast<int>(*n) : -1;
    for (int vk = 1; vk < 256; vk++)
        if (vh::iequals(keyText(vk), t)) return vk;
    return -1;
}

bool hookKeyUsable(int vk) { return vk == 0 || (vk > VK_XBUTTON2 && vk < 256 && !(vk >= VK_GAMEPAD_FIRST && vk <= VK_GAMEPAD_LAST)); }

void loadHookKeys() {
    for (int i = 0; i < VH_KEY_COUNT; i++) {
        const auto v = vh::config::get(vh::config::hookIni(), "keys", kHookKeyIni[i]);
        const int vk = v ? keyFromText(*v) : -1;
        g_hookKeys[i] = vk >= 0 && hookKeyUsable(vk) ? vk : kHookKeyDefaults[i];
    }
}

}  // namespace

void inputStart() {
    loadHookKeys();
    const auto& ext = vh::host::api->input_ext;
    ext.set_pad_keys(ext.ctx, true);
}

bool inputOnKey(uint8_t vk, bool down, uint16_t repeats, uint8_t modifiers) {
    if (!hookKeysPassed() && down && repeats == 0 && vk == g_hookKeys[VH_KEY_RELOAD].load() && vk) {
        vhLog("the reload key: plugins reload");
        requestPluginReload();
        return true;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_keys.size() < 512) g_keys.push_back({vk, down, repeats, modifiers});
    return false;
}

bool inputOnMouse(uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel) {
    g_wheel += wheel * 120;  // PengVIn counts notches, VhMouse WHEEL_DELTA units
    return false;
}

uint32_t inputOnGamepad(uint32_t slot, bool connected, pengvin_pad_t* pad) {
    if (slot >= 4 || !pad) return 0;
    const uint32_t frame = g_frame.load();
    uint32_t mask = 0;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_padOn[slot] = connected;
        if (connected) {
            g_pads[slot] = *pad;
            if (pad->buttons || std::abs(pad->left_x) > 0.3f || std::abs(pad->left_y) > 0.3f) {
                const pengvin_pad_vendor_t v = in().pad_vendor(slot);
                g_padKind = v == PENGVIN_PAD_VENDOR_XBOX ? VH_PAD_XBOX : v == PENGVIN_PAD_VENDOR_PLAYSTATION ? VH_PAD_PLAYSTATION : VH_PAD_OTHER;
            }
        }
        // a hold lapses when its plugin stopped asking: held this frame or the last
        for (const PadHold& h : g_holds)
            if (frame - h.frame <= 1) mask |= h.mask;
    }
    if (!mask || !connected) return 0;
    if (mask & VH_PADMASK_LT) pad->left_trigger = 0;
    if (mask & VH_PADMASK_RT) pad->right_trigger = 0;
    if (mask & VH_PADMASK_LEFT_STICK) pad->left_x = pad->left_y = 0;
    if (mask & VH_PADMASK_RIGHT_STICK) pad->right_x = pad->right_y = 0;
    const uint32_t buttons = pengvinOf(mask & 0xFFFF);
    pad->buttons &= ~buttons;
    return buttons;
}

void inputTick() {
    g_frame++;
    if (const uint32_t block = inputOwnersBlock()) blockGameInput(block);
    std::deque<KeyEvent> keys;
    std::vector<KeyboardHandler> handlers;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        keys.swap(g_keys);
        handlers = g_handlers;
        std::erase_if(g_holds, [](const PadHold& h) { return g_frame - h.frame > 60; });
    }
    if (keys.empty()) return;
    const auto& kb = vh::host::api->keyboard;
    for (const KeyEvent& k : keys) {
        const bool was = g_dispatchDown[k.vk];
        g_dispatchDown[k.vk] = k.down;
        struct Call {
            KeyboardHandler fn;
            DWORD key;
            WORD repeats;
            BYTE scan;
            BOOL alt, was, up;
        } c{nullptr, k.vk, static_cast<WORD>(std::max<int>(1, k.repeats)), static_cast<BYTE>(kb.scan_code(kb.ctx, k.vk)),
            (k.modifiers & PENGVIN_MOD_ALT) ? TRUE : FALSE, (was || k.repeats > 0) ? TRUE : FALSE, k.down ? FALSE : TRUE};
        for (KeyboardHandler h : handlers) {
            c.fn = h;
            const HMODULE m = moduleOf(reinterpret_cast<const void*>(h));
            if (!asScriptOf(m, [](void* p) {
                    auto* c = static_cast<Call*>(p);
                    c->fn(c->key, c->repeats, c->scan, FALSE, c->alt, c->was, c->up);
                }, &c)) {
                vhLog("a keyboard handler of %s faulted: unregistered", pluginName(m).c_str());
                keyboardHandlerUnregister(h);
                pluginFault(m, "a keyboard handler");
            }
        }
    }
}

void inputDrop(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    std::erase_if(g_holds, [&](const PadHold& h) { return h.module == module; });
    std::erase_if(g_handlers, [&](KeyboardHandler h) { return moduleOf(reinterpret_cast<const void*>(h)) == module; });
}

bool inputBlocked(uint32_t what) {
    for (int bit = 0; bit < 4; bit++)
        if ((what & (1u << bit)) && g_frame - g_blockedFrame[bit].load() <= 1) return true;
    return false;
}

VH_API void keyboardHandlerRegister(KeyboardHandler handler) {
    if (!handler) return;
    std::lock_guard<std::mutex> lock(g_lock);
    g_handlers.push_back(handler);
}

VH_API void keyboardHandlerUnregister(KeyboardHandler handler) {
    std::lock_guard<std::mutex> lock(g_lock);
    std::erase(g_handlers, handler);
}

VH_API BOOL keyIsDown(int vk) {
    if (vk < 1 || vk > 254) return FALSE;
    if (!inputOwnerAllows(callbackModule())) return FALSE;
    if (vk >= VK_GAMEPAD_FIRST && vk <= VK_GAMEPAD_LAST) return padKeyDown(vk) ? TRUE : FALSE;
    if (!in().window_focused()) return FALSE;
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2) {
        const auto& more = vh::host::api->input_more;
        const uint32_t b = more.mouse_buttons(more.ctx);
        const uint32_t bit = vk == VK_LBUTTON ? PENGVIN_MOUSE_LEFT : vk == VK_RBUTTON ? PENGVIN_MOUSE_RIGHT
                           : vk == VK_MBUTTON ? PENGVIN_MOUSE_MIDDLE : vk == VK_XBUTTON1 ? PENGVIN_MOUSE_X1 : PENGVIN_MOUSE_X2;
        return (b & bit) ? TRUE : FALSE;
    }
    return in().is_key_down(static_cast<uint8_t>(vk)) ? TRUE : FALSE;
}

VH_API void blockGameInput(uint32_t what) {
    uint32_t mask = 0;
    if (what & VH_BLOCK_KEYBOARD) mask |= PENGVIN_BLOCK_KEYBOARD;
    if (what & VH_BLOCK_PAD_NAV) mask |= PENGVIN_BLOCK_PAD_NAV;
    if (what & (VH_BLOCK_MOUSE | VH_BLOCK_MOUSE_POINTER)) mask |= PENGVIN_BLOCK_MOUSE;
    for (int bit = 0; bit < 4; bit++)
        if (what & (1u << bit)) g_blockedFrame[bit] = g_frame.load();
    if (mask) in().block_title(in().ctx, mask);
}

VH_API void blockGameKey(int vk) {
    if (vk < 1 || vk > 254) return;
    const auto& ext = vh::host::api->input_ext;
    ext.block_key(ext.ctx, static_cast<uint8_t>(vk));
}

VH_API BOOL holdGamePad(HMODULE module, const char* owner, uint32_t mask) {
    if (!mask || (mask & ~kKnownPadMask)) return FALSE;
    if (mask & XI_START) {
        vhLogOnce("pad start " + pluginName(module), "holdGamePad: %s asked to hold START, which can't be held (the pause menu always opens)",
                  pluginName(module).c_str());
        mask &= ~XI_START;
        if (!mask) return FALSE;
    }
    const std::string name = owner && *owner ? owner : pluginName(module);
    std::lock_guard<std::mutex> lock(g_lock);
    for (PadHold& h : g_holds)
        if (h.module == module && h.owner == name) {
            h.mask = mask, h.frame = g_frame;
            return TRUE;
        }
    g_holds.push_back({module, name, mask, g_frame});
    return TRUE;
}

VH_API int keyToText(DWORD vk, char* out, int cap) {
    if (vk > 255 || (vk >= VK_GAMEPAD_FIRST && vk <= VK_GAMEPAD_LAST)) return vh::copyUtf8(out, cap, "");
    uint8_t mods = 0;
    if (in().is_key_down(VK_SHIFT)) mods |= PENGVIN_MOD_SHIFT;
    if (in().is_key_down(VK_CONTROL)) mods |= PENGVIN_MOD_CTRL;
    if (in().is_key_down(VK_MENU)) mods |= PENGVIN_MOD_ALT;
    const auto& kb = vh::host::api->keyboard;
    uint8_t buf[64];
    const size_t n = kb.key_text(kb.ctx, static_cast<uint8_t>(vk), mods, buf, sizeof(buf));
    std::string text(reinterpret_cast<const char*>(buf), std::min(n, sizeof(buf)));
    // control characters type nothing a text box keeps
    if (text.size() == 1 && static_cast<unsigned char>(text[0]) < 0x20) text.clear();
    return vh::copyUtf8(out, cap, text);
}

VH_API BOOL getPadState(VhPad* out) {
    if (!out) return FALSE;
    *out = VhPad{};
    if (!vh::host::onScriptThread()) return FALSE;
    bool any = false;
    *out = mergedPad(&any);
    return any ? TRUE : FALSE;
}

VH_API int getPadKind() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_padKind;
}

VH_API BOOL getMouseState(VhMouse* out) {
    if (!out || out->size < sizeof(VhMouse)) return FALSE;
    const uint32_t size = out->size;
    std::memset(out, 0, sizeof(VhMouse));
    out->size = size;
    if (!in().window_focused()) return FALSE;
    const auto& more = vh::host::api->input_more;
    pengvin_pointer_view_t v{};
    v.size = sizeof(v);
    if (!more.pointer_view(more.ctx, &v)) return FALSE;
    // x and y in the game's picture, which the black bars around it are no part of
    const float pw = v.picture[2] - v.picture[0], ph = v.picture[3] - v.picture[1];
    out->x = pw > 0 ? (v.x - v.picture[0]) / pw : v.x;
    out->y = ph > 0 ? (v.y - v.picture[1]) / ph : v.y;
    out->inside = (v.flags & PENGVIN_POINTER_IN_PICTURE) ? TRUE : FALSE;
    out->buttons = more.mouse_buttons(more.ctx) & 7;
    out->wheel = g_wheel.load();
    return TRUE;
}

VH_API int getHookKey(int which) { return which >= 0 && which < VH_KEY_COUNT ? g_hookKeys[which].load() : -1; }

VH_API BOOL setHookKey(int which, int vk) {
    if (which < 0 || which >= VH_KEY_COUNT || !hookKeyUsable(vk)) return FALSE;
    if (vk && g_hookKeys[1 - which] == vk) return FALSE;  // the console and the reload can't share a key
    g_hookKeys[which] = vk;
    const std::string text = keyText(vk);
    vh::config::set(vh::config::hookIni(), "keys", kHookKeyIni[which], &text);
    vhLog("ViceHook's %s key is %s now", which == VH_KEY_CONSOLE ? "console" : "reload", text.c_str());
    return TRUE;
}

VH_API int getHookKeyName(int which, char* out, int cap) {
    if (which < 0 || which >= VH_KEY_COUNT) return -1;
    return vh::copyUtf8(out, cap, keyText(g_hookKeys[which]));
}

VH_API int getHookKeyDefault(int which) { return which >= 0 && which < VH_KEY_COUNT ? kHookKeyDefaults[which] : -1; }

VH_API BOOL resetHookKeys() {
    for (int i = 0; i < VH_KEY_COUNT; i++) {
        g_hookKeys[i] = kHookKeyDefaults[i];
        vh::config::set(vh::config::hookIni(), "keys", kHookKeyIni[i], nullptr);
    }
    return TRUE;
}

VH_API void passHookKeys(int ms) { g_hookKeysPassed = ms > 0 ? nowMs() + std::min(ms, 1000) : 0; }
