# generate src/exports/unsupported.cpp: a stub for each export of sdk/include/vicehook/main.h that no other source
# file defines. run it from anywhere after implementing an export, so its stub goes:
#   python3 tools/mkstubs.py
import os, re, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = open(root + '/sdk/include/vicehook/main.h').read()
defined = set()
for d, _, files in os.walk(root + '/src'):
    for f in files:
        if f.endswith('.cpp') and f != 'unsupported.cpp':
            for m in re.finditer(r'^VH_API[^(;]*?\b(\w+)\s*\(', open(os.path.join(d, f)).read(), re.M):
                defined.add(m.group(1))
declared = re.findall(r'^VH_API\s+[^;{]*?\b(\w+)\s*\(', src, re.M)
left = sorted(set(declared) - defined)
lines = src.split('\n')
decls = {}
for m in re.finditer(r'^VH_API\s+([^;{]*?)\b(\w+)\s*\(([^;]*?)\)\s*;', src, re.M | re.S):
    decls[m.group(2)] = (m.group(1).strip(), ' '.join(m.group(3).split()), src.count('\n', 0, m.start()))

def doc_mentions_minus_one(line_no):
    j = line_no - 1
    text = []
    while j >= 0 and line_no - j < 40 and not lines[j].startswith('// ----'):
        if lines[j].startswith('//'):
            text.append(lines[j])
        elif lines[j].strip() == '':
            break
        j -= 1
    return '-1' in ' '.join(text)

zero_int = {'gravityGet'}
groups = [
    ('the game\'s HUD: objective, hints, notices, subtitles, text cards and prompts', r'^hud'),
    ('map markers and sprites, and the game\'s pictures', r'^(mapMarker|mapSprite|uiPicture|pictureDictionaryLoad)'),
    ('the game\'s font atlases', r'^gameAtlas'),
    ('catalogues, thumbnails, items, awards, prices, shops and the wheel', r'^(catalog|thumb|item|award|shop|wheel|giveItem|wardrobeItems)'),
    ('money, outfits, the time-cycle and streaming', r'^(money|addStoryCash|outfit|spawnPedOutfit|timecycle|streamFiles)'),
    ('peds: clothes, body, bones and ammo', r'^ped'),
    ('vehicles: parts, paint, handling, plates, wheels and pedals', r'^(vehicle|addVehiclePart|removeVehiclePart|getVehicleParts|paintNearest)'),
    ('weapons\' stats, gravity and the camera', r'^(weaponStat|gravity|cameraView)'),
    ('the pause menu, settings and alert pages', r'^(pauseRow|settings|alert)'),
    ('saves and the autosave', r'^(saves|holdGameSaves|holdPauseSave|dropHeldSaves|autosaveRunning|pauseSavesRefused)'),
    ('the story flow and the game\'s scripts', r'^(flow|getFlow|setFlow|script(List|Statics|FunctionCall|NativeAs))'),
    ('the phone', r'^phone'),
    ('audio, radio and animated scenes', r'^(audio|radio|animScene)'),
    ('textures and text labels of the game\'s', r'^(texture|textLabel)'),
    ('the game\'s frame, its fields and functions', r'^(present|captureScreen|gameField|gameFn|gameImageSet)'),
    ('rpf mods, updates and support bundles', r'^(rpfMod|updates|supportBundle)'),
]
grouped = {g[0]: [] for g in groups}
other = []
for f in left:
    for title, rx in groups:
        if re.match(rx, f):
            grouped[title].append(f)
            break
    else:
        other.append(f)
if other:
    grouped['the rest'] = other

def stub(name):
    ret, params, line = decls[name]
    # name the char buffers and their caps so a stub can empty them
    ps = [p.strip() for p in params.split(',')] if params.strip() and params.strip() != 'void' else []
    named = []
    buf = None
    for i, p in enumerate(ps):
        pm = re.match(r'(.*?)(\w+)$', p)
        typ, pname = pm.group(1).strip(), pm.group(2)
        if typ in ('char*',) and i + 1 < len(ps) and re.match(r'int\s+\w*cap\w*$', ps[i + 1], re.I):
            buf = (pname, re.match(r'.*?(\w+)$', ps[i + 1]).group(1))
            named.append(p)
        elif buf and pname == buf[1]:
            named.append(p)
        else:
            named.append(typ)
    body = []
    body.append(f'    unsupported("{name}");')
    if buf:
        body.append(f'    vh::copyUtf8({buf[0]}, {buf[1]}, "");')
    if name.endswith('Error') and buf:
        body = [f'    return vh::copyUtf8({buf[0]}, {buf[1]}, kWhy);']
    elif ret == 'void':
        pass
    elif ret == 'BOOL' or ret == 'bool':
        body.append('    return FALSE;' if ret == 'BOOL' else '    return false;')
    elif ret in ('void*',):
        body.append('    return nullptr;')
    elif ret in ('uint32_t', 'uint64_t'):
        body.append('    return 0;')
    elif ret == 'float':
        body.append('    return 0;' if name in zero_int else '    return -1;')
    else:
        body.append('    return -1;' if doc_mentions_minus_one(line) else '    return 0;')
    sig = f'VH_API {ret} {name}({", ".join(named)})'
    return sig + ' {\n' + '\n'.join(body) + '\n}\n'

out = []
out.append('''// Exports whose Windows code reaches deep into the engine (its catalogues, HUD, pause menu, phone, saves...) or into
// Windows (Direct3D, the sound card, vicerpf.exe), and that the Linux port doesn't have yet. Each is here so a plugin
// built for them loads and runs: it returns the failure its documentation gives, getHookFeature says 0 for it, and its
// first call names it in ViceHook.log. Generated from sdk/include/vicehook/main.h by tools/mkstubs.py.
#include "core/strings.h"
#include "core/vicehook.h"
#include "exports/unsupported.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>

namespace {

constexpr char kWhy[] = "not in ViceHook for Linux yet";

/** the first call of an export that isn't here names it in the log */
void unsupported(const char* name) {
    vhLogOnce(std::string("unsupported ") + name, "%s: not in ViceHook for Linux yet: it does nothing", name);
}

// sorted, for exportUnsupported
constexpr const char* kNames[] = {''')
for f in sorted(left):
    out.append(f'    "{f}",')
out.append('''};

}  // namespace

bool exportUnsupported(const char* name) {
    return std::binary_search(std::begin(kNames), std::end(kNames), name,
                              [](const char* a, const char* b) { return std::strcmp(a, b) < 0; });
}
''')
for title, fs in grouped.items():
    if not fs:
        continue
    out.append(f'// ---- {title} ' + '-' * max(4, 113 - len(title)) + '\n')
    for f in fs:
        out.append(stub(f))
open(root + '/src/exports/unsupported.cpp', 'w').write('\n'.join(out))
