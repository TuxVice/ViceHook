# Third-party material

ViceHook for Linux is MIT licensed ([LICENSE](LICENSE)). It is a port of
[ViceHook](https://github.com/0x000NULL/vicehook) 0.38.0 by Ethan Aldrich (MIT), and much of its code is adapted
from ViceHook's own. The library, the SDK and the package also contain the material below, each under its own
licence. Ship this file with `LICENSE` wherever you ship the binaries.

## GTA VI NativeDB (CC BY 4.0)

`sdk/include/vicehook/natives.h` is ViceHook's `sdk/inc/natives.h`, unchanged. ViceHook made it from the GTA VI
NativeDB of ScriptHook VI (`github.com/modpapi/scripthook-vi`, `nativedb/db/1794606036/native_table_full.json`,
commit `505c54a`), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Names, ids, argument
types and confidence come from that database. The licence covers only the rights its contributors hold in the
database. It grants nothing over GTA VI or other Rockstar Games / Take-Two material or trademarks.

## PengVIn mod header (MIT)

`third_party/pengvin/pengvin_mod.h` is PengVIn's native mod ABI header, MIT licensed; its licence text is at the top
of the file.

## stb (public domain or MIT)

`third_party/stb/stb_truetype.h`, `stb_image.h` and `stb_rect_pack.h` are Sean Barrett's stb libraries
(github.com/nothings/stb, commit `f58f558c120e9b32c217290b80bad1a0729fbb2c`), in the public domain or under the MIT
licence, at your choice; the text is at the end of each file.

## Noto fonts (SIL Open Font License 1.1)

`assets/fonts/*.ttf` are faces of Noto Sans and Noto Serif by the Noto Project Authors, under the
[SIL Open Font License 1.1](assets/fonts/OFL.txt).
