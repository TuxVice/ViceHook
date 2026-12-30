# ViceHook for Linux

ViceHook's plugin API, running natively under PengVIn. Plugins are Linux shared libraries (`.so`) built against
ViceHook's SDK: they register scripts, call the game's natives, draw on the overlay, read the keyboard, the pad and
the mouse, send and receive events, and add pages to a menu.

## Installing plugins

Put each plugin's `.so` in the `plugins` folder beside this README. ViceHook loads them in name order when the game
starts. Press **Insert** in game to reload every plugin after you change one.

To switch a plugin off without removing it, list it in `ViceHook.ini` and press **Insert**:

```ini
[plugins]
off = ViceMenu.so, Other.so
```

Take it out of the list and press **Insert** again to turn it back on.

Windows plugins (`.asi` and `.dll`) don't load here: they need a Linux build made with ViceHook's Linux SDK.
ViceHook.log names any it skipped.

## Files

| File | What it is |
| --- | --- |
| `libViceHook.so` | ViceHook itself |
| `plugins/` | Your plugins |
| `fonts/` | The overlay's fonts (Noto, SIL Open Font License) |
| `examples/Hello.so` | A small example plugin; copy it into `plugins/` to try it |
| `ViceHook.log` | What ViceHook did this run, and why a plugin didn't load |
| `ViceHook.ini` | ViceHook's settings: `[keys] reload_key`, `[plugins] off` |

## What works

Scripts and `WAIT`, natives, native watchers, keyboard, pad and mouse input, input claims and owners, the overlay
(rectangles, gradients, lines, polygons, text in six fonts and your own, pictures and GIFs, clips, layers), events,
menu pages, entity owner tags, `gameState`, ray casts, memory reads and writes, hooks on the game's functions,
pattern searches and plugin settings files.

On game build 1.0.2.1 also: spawning objects, peds and vehicles, giving weapons, and listing the world's peds,
vehicles and objects.

The parts of ViceHook that reach deep into the engine (the game's own HUD, pause menu, phone, saves, catalogues,
handling and so on) are not in this port yet. A plugin that calls one still loads: the call does nothing, returns
its failure value, and ViceHook.log names it once.

ViceHook is MIT licensed. See `LICENSE` and `NOTICE.md`.
