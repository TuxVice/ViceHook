// Exports whose Windows code reaches deep into the engine (its catalogues, HUD, pause menu, phone, saves...) or into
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
constexpr const char* kNames[] = {
    "addStoryCash",
    "addVehiclePart",
    "alertClose",
    "alertOpen",
    "alertPoll",
    "alertState",
    "alertUpdate",
    "animSceneBind",
    "animSceneEnter",
    "animSceneGet",
    "animSceneList",
    "animSceneMake",
    "animSceneRelease",
    "animSceneSet",
    "animSceneStart",
    "animSceneState",
    "audioError",
    "audioMove",
    "audioPlay",
    "audioPlayAt",
    "audioPlaying",
    "audioState",
    "audioStop",
    "audioVolume",
    "autosaveRunning",
    "awardAdd",
    "awardHas",
    "awardRemove",
    "cameraViewMode",
    "cameraViewModeSet",
    "captureScreen",
    "captureScreenState",
    "catalogGet",
    "catalogGetError",
    "dropHeldSaves",
    "flowRun",
    "gameAtlas",
    "gameAtlasAt",
    "gameAtlasAtError",
    "gameAtlasAtGlyph",
    "gameAtlasAtIcon",
    "gameAtlasError",
    "gameAtlasFont",
    "gameAtlasGlyph",
    "gameAtlasIcon",
    "gameAtlasIconName",
    "gameAtlasSdf",
    "gameAtlasSdfError",
    "gameAtlasSdfGlyph",
    "gameFieldGet",
    "gameFieldInfo",
    "gameFieldSet",
    "gameFn",
    "gameImageSet",
    "getFlowActiveNodes",
    "getFlowState",
    "getVehicleParts",
    "giveItem",
    "gravityGet",
    "gravityReset",
    "gravitySet",
    "holdGameSaves",
    "holdPauseSave",
    "hudHint",
    "hudHintClear",
    "hudMessageStatus",
    "hudNotice",
    "hudNoticeClear",
    "hudObjective",
    "hudObjectiveClear",
    "hudObjectiveGet",
    "hudPrompt",
    "hudPromptDelete",
    "hudPromptFor",
    "hudPromptPressed",
    "hudPromptShown",
    "hudSubtitle",
    "hudSubtitleClear",
    "hudSubtitleCount",
    "hudTextCard",
    "hudTextCardClear",
    "hudTextCardOpened",
    "hudTextCardStatus",
    "itemAwardGrant",
    "itemCount",
    "itemInfoAdd",
    "itemInfoHas",
    "itemInfoRemove",
    "itemPriceAdd",
    "itemPriceHas",
    "itemPriceRemove",
    "mapMarkerAdd",
    "mapMarkerAddForEntity",
    "mapMarkerColour",
    "mapMarkerInfo",
    "mapMarkerMove",
    "mapMarkerName",
    "mapMarkerRemove",
    "mapMarkerScale",
    "mapMarkerSprite",
    "mapSpriteAdd",
    "mapSpriteRestore",
    "mapSpriteSwap",
    "moneyAdd",
    "moneyGet",
    "outfitApply",
    "outfitRelease",
    "outfitSave",
    "paintNearest",
    "pauseRowAdd",
    "pauseRowInfo",
    "pauseRowPass",
    "pauseRowRemove",
    "pauseSavesRefused",
    "pedAmmo",
    "pedAmmoSet",
    "pedBody",
    "pedBodySet",
    "pedBoneRotationClear",
    "pedBoneRotationSet",
    "pedBoneTransformClear",
    "pedBoneTransformSet",
    "pedBonesSet",
    "pedWorn",
    "pedWornEquip",
    "pedWornKeys",
    "pedWornRemove",
    "pedWornRemoveCategories",
    "pedsDressed",
    "phoneAppAdd",
    "phoneAppBadge",
    "phoneAppRemove",
    "phoneAppShown",
    "phoneCall",
    "phoneContacts",
    "phoneFocusedApp",
    "phoneHomeApps",
    "phoneHomeGeneration",
    "phoneHomeStatus",
    "phoneMessageState",
    "phoneMessages",
    "phoneReminders",
    "phoneScreenOpen",
    "phoneScreenShow",
    "phoneSimThreads",
    "phoneSims",
    "phoneThreads",
    "pictureDictionaryLoad",
    "presentRegister",
    "presentSeen",
    "presentUnregister",
    "radioStationAdd",
    "radioStationIcon",
    "radioStationNow",
    "radioStationRemove",
    "radioStationTune",
    "removeVehiclePart",
    "rpfModInfo",
    "rpfModInstall",
    "rpfModJobOutput",
    "rpfModJobState",
    "rpfModList",
    "rpfModUninstall",
    "savesBackup",
    "savesCancel",
    "savesInfo",
    "savesList",
    "savesRestore",
    "savesState",
    "scriptFunctionCall",
    "scriptList",
    "scriptNativeAs",
    "scriptStatics",
    "setFlowRunning",
    "settingsRowAdd",
    "settingsRowRemove",
    "settingsSectionAdd",
    "settingsSectionRemove",
    "shopItemAdd",
    "shopItemRemove",
    "shopItems",
    "spawnPedOutfit",
    "streamFiles",
    "supportBundle",
    "textLabelClear",
    "textLabelGet",
    "textLabelSet",
    "textureReplace",
    "textureSwapAdd",
    "textureSwapReads",
    "textureSwapRemove",
    "thumbGet",
    "thumbGetError",
    "timecycleClear",
    "timecycleSet",
    "timecycleVarClear",
    "timecycleVarGet",
    "timecycleVarSet",
    "uiPictureRestore",
    "uiPictureSwap",
    "updatesAnswer",
    "updatesCheck",
    "updatesList",
    "updatesState",
    "updatesStatus",
    "vehicleHandlingGet",
    "vehicleHandlingReset",
    "vehicleHandlingSet",
    "vehicleModFits",
    "vehiclePaintNearest",
    "vehiclePartValue",
    "vehiclePedal",
    "vehiclePlateGet",
    "vehiclePlateSet",
    "vehicleSirenTraffic",
    "vehicleWheels",
    "wardrobeItems",
    "weaponStatClear",
    "weaponStatGet",
    "weaponStatSet",
    "wheelItemAdd",
    "wheelItemHas",
    "wheelItemRemove",
};

}  // namespace

bool exportUnsupported(const char* name) {
    return std::binary_search(std::begin(kNames), std::end(kNames), name,
                              [](const char* a, const char* b) { return std::strcmp(a, b) < 0; });
}

// ---- the game's HUD: objective, hints, notices, subtitles, text cards and prompts -------------------------------------

VH_API int hudHint(const char*, const char*, float) {
    unsupported("hudHint");
    return -1;
}

VH_API void hudHintClear(int) {
    unsupported("hudHintClear");
}

VH_API int hudMessageStatus(int) {
    unsupported("hudMessageStatus");
    return -1;
}

VH_API int hudNotice(int, const char*, float) {
    unsupported("hudNotice");
    return -1;
}

VH_API void hudNoticeClear(int, int) {
    unsupported("hudNoticeClear");
}

VH_API BOOL hudObjective(const char*, int) {
    unsupported("hudObjective");
    return FALSE;
}

VH_API BOOL hudObjectiveClear() {
    unsupported("hudObjectiveClear");
    return FALSE;
}

VH_API int hudObjectiveGet(char* out, int cap) {
    unsupported("hudObjectiveGet");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API int hudPrompt(const char*) {
    unsupported("hudPrompt");
    return -1;
}

VH_API void hudPromptDelete(int) {
    unsupported("hudPromptDelete");
}

VH_API int hudPromptFor(const char*, uint32_t) {
    unsupported("hudPromptFor");
    return -1;
}

VH_API BOOL hudPromptPressed(int) {
    unsupported("hudPromptPressed");
    return FALSE;
}

VH_API BOOL hudPromptShown(int) {
    unsupported("hudPromptShown");
    return FALSE;
}

VH_API uint32_t hudSubtitle(const char*, int) {
    unsupported("hudSubtitle");
    return 0;
}

VH_API BOOL hudSubtitleClear(uint32_t) {
    unsupported("hudSubtitleClear");
    return FALSE;
}

VH_API int hudSubtitleCount() {
    unsupported("hudSubtitleCount");
    return -1;
}

VH_API int hudTextCard(const char*, const char*, uint64_t, float, int) {
    unsupported("hudTextCard");
    return -1;
}

VH_API void hudTextCardClear(int) {
    unsupported("hudTextCardClear");
}

VH_API BOOL hudTextCardOpened(int) {
    unsupported("hudTextCardOpened");
    return FALSE;
}

VH_API int hudTextCardStatus(int) {
    unsupported("hudTextCardStatus");
    return -1;
}

// ---- map markers and sprites, and the game's pictures -----------------------------------------------------------------

VH_API int mapMarkerAdd(Vector3, uint32_t) {
    unsupported("mapMarkerAdd");
    return -1;
}

VH_API int mapMarkerAddForEntity(Entity, uint32_t) {
    unsupported("mapMarkerAddForEntity");
    return -1;
}

VH_API BOOL mapMarkerColour(int, uint32_t) {
    unsupported("mapMarkerColour");
    return FALSE;
}

VH_API BOOL mapMarkerInfo(int, VhMarkerInfo*) {
    unsupported("mapMarkerInfo");
    return FALSE;
}

VH_API BOOL mapMarkerMove(int, Vector3) {
    unsupported("mapMarkerMove");
    return FALSE;
}

VH_API BOOL mapMarkerName(int, uint32_t) {
    unsupported("mapMarkerName");
    return FALSE;
}

VH_API BOOL mapMarkerRemove(int) {
    unsupported("mapMarkerRemove");
    return FALSE;
}

VH_API BOOL mapMarkerScale(int, float) {
    unsupported("mapMarkerScale");
    return FALSE;
}

VH_API BOOL mapMarkerSprite(int, uint32_t) {
    unsupported("mapMarkerSprite");
    return FALSE;
}

VH_API uint32_t mapSpriteAdd(const char*, const char*) {
    unsupported("mapSpriteAdd");
    return 0;
}

VH_API void mapSpriteRestore(uint32_t) {
    unsupported("mapSpriteRestore");
}

VH_API BOOL mapSpriteSwap(uint32_t, const char*, const char*) {
    unsupported("mapSpriteSwap");
    return FALSE;
}

VH_API int pictureDictionaryLoad(const char*) {
    unsupported("pictureDictionaryLoad");
    return -1;
}

VH_API void uiPictureRestore(uint64_t) {
    unsupported("uiPictureRestore");
}

VH_API BOOL uiPictureSwap(uint64_t, const char*, const char*) {
    unsupported("uiPictureSwap");
    return FALSE;
}

// ---- the game's font atlases ------------------------------------------------------------------------------------------

VH_API int gameAtlas(int*, int*, int*, float*) {
    unsupported("gameAtlas");
    return -1;
}

VH_API int gameAtlasAt(const char*, float, int*, int*, int*) {
    unsupported("gameAtlasAt");
    return -1;
}

VH_API int gameAtlasAtError(const char*, float, char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API BOOL gameAtlasAtGlyph(const char*, float, const char*, uint32_t, VhAtlasPlace*) {
    unsupported("gameAtlasAtGlyph");
    return FALSE;
}

VH_API BOOL gameAtlasAtIcon(float, const char*, VhAtlasPlace*) {
    unsupported("gameAtlasAtIcon");
    return FALSE;
}

VH_API int gameAtlasError(char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API BOOL gameAtlasFont(int, char* name, int cap, float*, float*) {
    unsupported("gameAtlasFont");
    vh::copyUtf8(name, cap, "");
    return FALSE;
}

VH_API BOOL gameAtlasGlyph(const char*, uint32_t, VhAtlasPlace*) {
    unsupported("gameAtlasGlyph");
    return FALSE;
}

VH_API BOOL gameAtlasIcon(const char*, VhAtlasPlace*) {
    unsupported("gameAtlasIcon");
    return FALSE;
}

VH_API BOOL gameAtlasIconName(int, char* name, int cap) {
    unsupported("gameAtlasIconName");
    vh::copyUtf8(name, cap, "");
    return FALSE;
}

VH_API int gameAtlasSdf(const char*, int*, int*, int*, float*, float*) {
    unsupported("gameAtlasSdf");
    return -1;
}

VH_API int gameAtlasSdfError(const char*, char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API BOOL gameAtlasSdfGlyph(const char*, const char*, uint32_t, VhAtlasPlace*) {
    unsupported("gameAtlasSdfGlyph");
    return FALSE;
}

// ---- catalogues, thumbnails, items, awards, prices, shops and the wheel -----------------------------------------------

VH_API BOOL awardAdd(uint32_t, uint32_t, uint32_t) {
    unsupported("awardAdd");
    return FALSE;
}

VH_API BOOL awardHas(uint32_t) {
    unsupported("awardHas");
    return FALSE;
}

VH_API BOOL awardRemove(uint32_t) {
    unsupported("awardRemove");
    return FALSE;
}

VH_API int catalogGet(const char*, char* out, int cap) {
    unsupported("catalogGet");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API int catalogGetError(char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API BOOL giveItem(Ped, uint32_t, int) {
    unsupported("giveItem");
    return FALSE;
}

VH_API uint32_t itemAwardGrant(uint32_t) {
    unsupported("itemAwardGrant");
    return 0;
}

VH_API int itemCount(Ped, uint32_t) {
    unsupported("itemCount");
    return -1;
}

VH_API BOOL itemInfoAdd(uint32_t, uint32_t) {
    unsupported("itemInfoAdd");
    return FALSE;
}

VH_API BOOL itemInfoHas(uint32_t) {
    unsupported("itemInfoHas");
    return FALSE;
}

VH_API BOOL itemInfoRemove(uint32_t) {
    unsupported("itemInfoRemove");
    return FALSE;
}

VH_API BOOL itemPriceAdd(uint32_t, uint32_t) {
    unsupported("itemPriceAdd");
    return FALSE;
}

VH_API BOOL itemPriceHas(uint32_t) {
    unsupported("itemPriceHas");
    return FALSE;
}

VH_API BOOL itemPriceRemove(uint32_t) {
    unsupported("itemPriceRemove");
    return FALSE;
}

VH_API BOOL shopItemAdd(uint32_t, uint32_t, uint32_t) {
    unsupported("shopItemAdd");
    return FALSE;
}

VH_API BOOL shopItemRemove(uint32_t, uint32_t, uint32_t) {
    unsupported("shopItemRemove");
    return FALSE;
}

VH_API int shopItems(uint32_t, uint32_t*, int) {
    unsupported("shopItems");
    return -1;
}

VH_API int thumbGet(const char*, const char*, int) {
    unsupported("thumbGet");
    return -1;
}

VH_API int thumbGetError(char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API int wardrobeItems(Ped, uint32_t*, int) {
    unsupported("wardrobeItems");
    return -1;
}

VH_API BOOL wheelItemAdd(uint32_t) {
    unsupported("wheelItemAdd");
    return FALSE;
}

VH_API BOOL wheelItemHas(uint32_t) {
    unsupported("wheelItemHas");
    return FALSE;
}

VH_API BOOL wheelItemRemove(uint32_t) {
    unsupported("wheelItemRemove");
    return FALSE;
}

// ---- money, outfits, the time-cycle and streaming ---------------------------------------------------------------------

VH_API BOOL addStoryCash() {
    unsupported("addStoryCash");
    return FALSE;
}

VH_API BOOL moneyAdd(int, int64_t) {
    unsupported("moneyAdd");
    return FALSE;
}

VH_API int64_t moneyGet(int) {
    unsupported("moneyGet");
    return -1;
}

VH_API BOOL outfitApply(Ped, uint32_t) {
    unsupported("outfitApply");
    return FALSE;
}

VH_API void outfitRelease(uint32_t) {
    unsupported("outfitRelease");
}

VH_API uint32_t outfitSave(Ped) {
    unsupported("outfitSave");
    return 0;
}

VH_API BOOL spawnPedOutfit(uint64_t, Vector3, float, uint32_t, Ped*) {
    unsupported("spawnPedOutfit");
    return FALSE;
}

VH_API int streamFiles(uint32_t, VhStreamFile*, int) {
    unsupported("streamFiles");
    return -1;
}

VH_API void timecycleClear() {
    unsupported("timecycleClear");
}

VH_API BOOL timecycleSet(uint32_t, float) {
    unsupported("timecycleSet");
    return FALSE;
}

VH_API void timecycleVarClear(uint32_t) {
    unsupported("timecycleVarClear");
}

VH_API BOOL timecycleVarGet(uint32_t, float*) {
    unsupported("timecycleVarGet");
    return FALSE;
}

VH_API BOOL timecycleVarSet(uint32_t, float) {
    unsupported("timecycleVarSet");
    return FALSE;
}

// ---- peds: clothes, body, bones and ammo ------------------------------------------------------------------------------

VH_API int pedAmmo(Ped, VhAmmo*, int) {
    unsupported("pedAmmo");
    return -1;
}

VH_API BOOL pedAmmoSet(Ped, uint32_t, int, int) {
    unsupported("pedAmmoSet");
    return FALSE;
}

VH_API int pedBody(Ped, VhBodyControl*, int) {
    unsupported("pedBody");
    return -1;
}

VH_API BOOL pedBodySet(Ped, uint32_t, float) {
    unsupported("pedBodySet");
    return FALSE;
}

VH_API void pedBoneRotationClear(Ped, int) {
    unsupported("pedBoneRotationClear");
}

VH_API BOOL pedBoneRotationSet(Ped, int, float, float, float) {
    unsupported("pedBoneRotationSet");
    return FALSE;
}

VH_API void pedBoneTransformClear(Ped, int) {
    unsupported("pedBoneTransformClear");
}

VH_API BOOL pedBoneTransformSet(Ped, int, float, float, float, float, float, float) {
    unsupported("pedBoneTransformSet");
    return FALSE;
}

VH_API int pedBonesSet(Ped, VhBonePose*, int, int) {
    unsupported("pedBonesSet");
    return -1;
}

VH_API int pedWorn(Ped, VhWornPiece*, int) {
    unsupported("pedWorn");
    return -1;
}

VH_API BOOL pedWornEquip(Ped, const uint8_t*) {
    unsupported("pedWornEquip");
    return FALSE;
}

VH_API int pedWornKeys(Ped, VhWornKey*, int) {
    unsupported("pedWornKeys");
    return -1;
}

VH_API BOOL pedWornRemove(Ped, uint32_t) {
    unsupported("pedWornRemove");
    return FALSE;
}

VH_API BOOL pedWornRemoveCategories(Ped, const uint32_t*, int) {
    unsupported("pedWornRemoveCategories");
    return FALSE;
}

VH_API int pedsDressed(Ped*, int) {
    unsupported("pedsDressed");
    return -1;
}

// ---- vehicles: parts, paint, handling, plates, wheels and pedals ------------------------------------------------------

VH_API BOOL addVehiclePart(Vehicle, uint32_t) {
    unsupported("addVehiclePart");
    return FALSE;
}

VH_API int getVehicleParts(Vehicle, uint32_t*, int) {
    unsupported("getVehicleParts");
    return -1;
}

VH_API BOOL paintNearest(int, uint32_t, uint32_t*, uint32_t*, float*) {
    unsupported("paintNearest");
    return FALSE;
}

VH_API BOOL removeVehiclePart(Vehicle, uint32_t) {
    unsupported("removeVehiclePart");
    return FALSE;
}

VH_API BOOL vehicleHandlingGet(Vehicle, uint32_t, float*) {
    unsupported("vehicleHandlingGet");
    return FALSE;
}

VH_API void vehicleHandlingReset(Vehicle) {
    unsupported("vehicleHandlingReset");
}

VH_API BOOL vehicleHandlingSet(Vehicle, uint32_t, float) {
    unsupported("vehicleHandlingSet");
    return FALSE;
}

VH_API int vehicleModFits(Vehicle, uint32_t) {
    unsupported("vehicleModFits");
    return -1;
}

VH_API BOOL vehiclePaintNearest(Vehicle, int, uint32_t, uint32_t*, uint32_t*, float*) {
    unsupported("vehiclePaintNearest");
    return FALSE;
}

VH_API BOOL vehiclePartValue(uint32_t, uint32_t, float*) {
    unsupported("vehiclePartValue");
    return FALSE;
}

VH_API BOOL vehiclePedal(Ped, int, float, int) {
    unsupported("vehiclePedal");
    return FALSE;
}

VH_API BOOL vehiclePlateGet(Vehicle, char* out, int cap) {
    unsupported("vehiclePlateGet");
    vh::copyUtf8(out, cap, "");
    return FALSE;
}

VH_API BOOL vehiclePlateSet(Vehicle, const char*) {
    unsupported("vehiclePlateSet");
    return FALSE;
}

VH_API BOOL vehicleSirenTraffic(Vehicle, BOOL) {
    unsupported("vehicleSirenTraffic");
    return FALSE;
}

VH_API int vehicleWheels(Ped, VhWheel*, int) {
    unsupported("vehicleWheels");
    return -1;
}

// ---- weapons' stats, gravity and the camera ---------------------------------------------------------------------------

VH_API int cameraViewMode() {
    unsupported("cameraViewMode");
    return -1;
}

VH_API BOOL cameraViewModeSet(int) {
    unsupported("cameraViewModeSet");
    return FALSE;
}

VH_API float gravityGet() {
    unsupported("gravityGet");
    return 0;
}

VH_API BOOL gravityReset(HMODULE) {
    unsupported("gravityReset");
    return FALSE;
}

VH_API BOOL gravitySet(HMODULE, float) {
    unsupported("gravitySet");
    return FALSE;
}

VH_API BOOL weaponStatClear(uint32_t, const char*) {
    unsupported("weaponStatClear");
    return FALSE;
}

VH_API BOOL weaponStatGet(uint32_t, const char*, float*) {
    unsupported("weaponStatGet");
    return FALSE;
}

VH_API BOOL weaponStatSet(uint32_t, const char*, float) {
    unsupported("weaponStatSet");
    return FALSE;
}

// ---- the pause menu, settings and alert pages -------------------------------------------------------------------------

VH_API BOOL alertClose(int) {
    unsupported("alertClose");
    return FALSE;
}

VH_API int alertOpen(const char*, const char*, const char*) {
    unsupported("alertOpen");
    return -1;
}

VH_API int alertPoll(int) {
    unsupported("alertPoll");
    return -1;
}

VH_API int alertState(int) {
    unsupported("alertState");
    return -1;
}

VH_API BOOL alertUpdate(int, const char*, const char*, const char*) {
    unsupported("alertUpdate");
    return FALSE;
}

VH_API int pauseRowAdd(const char*, const char*, VhPauseRowFn, void*) {
    unsupported("pauseRowAdd");
    return 0;
}

VH_API BOOL pauseRowInfo(int, VhPauseRowInfo*) {
    unsupported("pauseRowInfo");
    return FALSE;
}

VH_API BOOL pauseRowPass(int, BOOL) {
    unsupported("pauseRowPass");
    return FALSE;
}

VH_API BOOL pauseRowRemove(int) {
    unsupported("pauseRowRemove");
    return FALSE;
}

VH_API int settingsRowAdd(int, const char*, VhSettingsRowFn, void*) {
    unsupported("settingsRowAdd");
    return 0;
}

VH_API BOOL settingsRowRemove(int) {
    unsupported("settingsRowRemove");
    return FALSE;
}

VH_API int settingsSectionAdd(const char*) {
    unsupported("settingsSectionAdd");
    return 0;
}

VH_API BOOL settingsSectionRemove(int) {
    unsupported("settingsSectionRemove");
    return FALSE;
}

// ---- saves and the autosave -------------------------------------------------------------------------------------------

VH_API int autosaveRunning() {
    unsupported("autosaveRunning");
    return -1;
}

VH_API void dropHeldSaves(uint32_t) {
    unsupported("dropHeldSaves");
}

VH_API uint32_t holdGameSaves(DWORD) {
    unsupported("holdGameSaves");
    return 0;
}

VH_API BOOL holdPauseSave(DWORD, const char*) {
    unsupported("holdPauseSave");
    return FALSE;
}

VH_API int pauseSavesRefused() {
    unsupported("pauseSavesRefused");
    return -1;
}

VH_API int savesBackup() {
    unsupported("savesBackup");
    return 0;
}

VH_API int savesCancel() {
    unsupported("savesCancel");
    return 0;
}

VH_API int savesInfo(char* out, int cap) {
    unsupported("savesInfo");
    vh::copyUtf8(out, cap, "");
    return 0;
}

VH_API int savesList(char* out, int cap) {
    unsupported("savesList");
    vh::copyUtf8(out, cap, "");
    return 0;
}

VH_API int savesRestore(const char*) {
    unsupported("savesRestore");
    return 0;
}

VH_API int savesState() {
    unsupported("savesState");
    return 0;
}

// ---- the story flow and the game's scripts ----------------------------------------------------------------------------

VH_API int flowRun(const char*, char* out, int cap) {
    unsupported("flowRun");
    vh::copyUtf8(out, cap, "");
    return 0;
}

VH_API int getFlowActiveNodes(uint32_t*, int) {
    unsupported("getFlowActiveNodes");
    return -1;
}

VH_API BOOL getFlowState(VhFlow*) {
    unsupported("getFlowState");
    return FALSE;
}

VH_API BOOL scriptFunctionCall(uint32_t, uint32_t, const uint64_t*, int, uint64_t*, int) {
    unsupported("scriptFunctionCall");
    return FALSE;
}

VH_API int scriptList(uint32_t*, uint32_t*, int) {
    unsupported("scriptList");
    return -1;
}

VH_API BOOL scriptNativeAs(uint32_t, uint64_t, const uint64_t*, int, uint64_t*, int) {
    unsupported("scriptNativeAs");
    return FALSE;
}

VH_API void* scriptStatics(uint32_t, uint32_t) {
    unsupported("scriptStatics");
    return nullptr;
}

VH_API BOOL setFlowRunning(BOOL) {
    unsupported("setFlowRunning");
    return FALSE;
}

// ---- the phone --------------------------------------------------------------------------------------------------------

VH_API BOOL phoneAppAdd(uint32_t, uint64_t) {
    unsupported("phoneAppAdd");
    return FALSE;
}

VH_API BOOL phoneAppBadge(uint32_t, BOOL) {
    unsupported("phoneAppBadge");
    return FALSE;
}

VH_API BOOL phoneAppRemove(uint32_t) {
    unsupported("phoneAppRemove");
    return FALSE;
}

VH_API int phoneAppShown(uint32_t) {
    unsupported("phoneAppShown");
    return -1;
}

VH_API int phoneCall(VhPhoneCall*) {
    unsupported("phoneCall");
    return -1;
}

VH_API int phoneContacts(VhPhoneContact*, int) {
    unsupported("phoneContacts");
    return -1;
}

VH_API uint32_t phoneFocusedApp() {
    unsupported("phoneFocusedApp");
    return 0;
}

VH_API int phoneHomeApps(uint32_t*, int) {
    unsupported("phoneHomeApps");
    return -1;
}

VH_API int phoneHomeGeneration() {
    unsupported("phoneHomeGeneration");
    return -1;
}

VH_API int phoneHomeStatus(uint32_t*, uint32_t*, int) {
    unsupported("phoneHomeStatus");
    return -1;
}

VH_API int phoneMessageState(uint32_t) {
    unsupported("phoneMessageState");
    return -1;
}

VH_API int phoneMessages(uint32_t, uint32_t*, int) {
    unsupported("phoneMessages");
    return -1;
}

VH_API int phoneReminders(VhPhoneReminder*, int) {
    unsupported("phoneReminders");
    return -1;
}

VH_API BOOL phoneScreenOpen() {
    unsupported("phoneScreenOpen");
    return FALSE;
}

VH_API BOOL phoneScreenShow(int) {
    unsupported("phoneScreenShow");
    return FALSE;
}

VH_API int phoneSimThreads(uint32_t, uint32_t*, int) {
    unsupported("phoneSimThreads");
    return -1;
}

VH_API int phoneSims(VhPhoneSim*, int) {
    unsupported("phoneSims");
    return -1;
}

VH_API int phoneThreads(VhPhoneThread*, int) {
    unsupported("phoneThreads");
    return -1;
}

// ---- audio, radio and animated scenes ---------------------------------------------------------------------------------

VH_API BOOL animSceneBind(int, uint32_t, Entity) {
    unsupported("animSceneBind");
    return FALSE;
}

VH_API BOOL animSceneEnter(int, Ped, uint32_t) {
    unsupported("animSceneEnter");
    return FALSE;
}

VH_API BOOL animSceneGet(int, uint32_t, int, double*) {
    unsupported("animSceneGet");
    return FALSE;
}

VH_API int animSceneList(int*, int) {
    unsupported("animSceneList");
    return -1;
}

VH_API int animSceneMake(uint32_t, const float*) {
    unsupported("animSceneMake");
    return -1;
}

VH_API BOOL animSceneRelease(int) {
    unsupported("animSceneRelease");
    return FALSE;
}

VH_API BOOL animSceneSet(int, uint32_t, int, double) {
    unsupported("animSceneSet");
    return FALSE;
}

VH_API BOOL animSceneStart(int) {
    unsupported("animSceneStart");
    return FALSE;
}

VH_API int animSceneState(int, uint32_t*) {
    unsupported("animSceneState");
    return -1;
}

VH_API int audioError(char* out, int cap) {
    return vh::copyUtf8(out, cap, kWhy);
}

VH_API BOOL audioMove(int, Vector3) {
    unsupported("audioMove");
    return FALSE;
}

VH_API int audioPlay(const wchar_t*, float, BOOL) {
    unsupported("audioPlay");
    return 0;
}

VH_API int audioPlayAt(const wchar_t*, Vector3, float, float, BOOL) {
    unsupported("audioPlayAt");
    return 0;
}

VH_API int audioPlaying(int) {
    unsupported("audioPlaying");
    return -1;
}

VH_API BOOL audioState(int, uint64_t*, float*) {
    unsupported("audioState");
    return FALSE;
}

VH_API BOOL audioStop(int) {
    unsupported("audioStop");
    return FALSE;
}

VH_API BOOL audioVolume(int, float) {
    unsupported("audioVolume");
    return FALSE;
}

VH_API uint32_t radioStationAdd(const char*, const char*, const wchar_t*) {
    unsupported("radioStationAdd");
    return 0;
}

VH_API BOOL radioStationIcon(uint32_t, uint64_t) {
    unsupported("radioStationIcon");
    return FALSE;
}

VH_API uint32_t radioStationNow() {
    unsupported("radioStationNow");
    return 0;
}

VH_API BOOL radioStationRemove(uint32_t) {
    unsupported("radioStationRemove");
    return FALSE;
}

VH_API BOOL radioStationTune(uint32_t) {
    unsupported("radioStationTune");
    return FALSE;
}

// ---- textures and text labels of the game's ---------------------------------------------------------------------------

VH_API void textLabelClear(uint32_t) {
    unsupported("textLabelClear");
}

VH_API int textLabelGet(uint32_t, char* out, int cap) {
    unsupported("textLabelGet");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API BOOL textLabelSet(uint32_t, const char*) {
    unsupported("textLabelSet");
    return FALSE;
}

VH_API int textureReplace(const char*, uint64_t, const char*) {
    unsupported("textureReplace");
    return 0;
}

VH_API int textureSwapAdd(const char*, uint64_t, uint32_t, uint32_t, const void*) {
    unsupported("textureSwapAdd");
    return 0;
}

VH_API int textureSwapReads(int) {
    unsupported("textureSwapReads");
    return -1;
}

VH_API BOOL textureSwapRemove(int) {
    unsupported("textureSwapRemove");
    return FALSE;
}

// ---- the game's frame, its fields and functions -----------------------------------------------------------------------

VH_API int captureScreen(const char*, BOOL) {
    unsupported("captureScreen");
    return 0;
}

VH_API int captureScreenState(int) {
    unsupported("captureScreenState");
    return -1;
}

VH_API BOOL gameFieldGet(Entity, const char*, double*) {
    unsupported("gameFieldGet");
    return FALSE;
}

VH_API int gameFieldInfo(const char*, char* out, int cap) {
    unsupported("gameFieldInfo");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API BOOL gameFieldSet(Entity, const char*, double) {
    unsupported("gameFieldSet");
    return FALSE;
}

VH_API void* gameFn(const char*) {
    unsupported("gameFn");
    return nullptr;
}

VH_API BOOL gameImageSet(void*, uint64_t) {
    unsupported("gameImageSet");
    return FALSE;
}

VH_API int presentRegister(VhPresentFn, void*) {
    unsupported("presentRegister");
    return 0;
}

VH_API BOOL presentSeen() {
    unsupported("presentSeen");
    return FALSE;
}

VH_API BOOL presentUnregister(int) {
    unsupported("presentUnregister");
    return FALSE;
}

// ---- rpf mods, updates and support bundles ----------------------------------------------------------------------------

VH_API int rpfModInfo(char* out, int cap) {
    unsupported("rpfModInfo");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API int rpfModInstall(const char*) {
    unsupported("rpfModInstall");
    return 0;
}

VH_API int rpfModJobOutput(int, char* out, int cap) {
    unsupported("rpfModJobOutput");
    vh::copyUtf8(out, cap, "");
    return -1;
}

VH_API int rpfModJobState(int) {
    unsupported("rpfModJobState");
    return 0;
}

VH_API int rpfModList() {
    unsupported("rpfModList");
    return 0;
}

VH_API int rpfModUninstall(const char*) {
    unsupported("rpfModUninstall");
    return 0;
}

VH_API BOOL supportBundle(char* outPath, int cap) {
    unsupported("supportBundle");
    vh::copyUtf8(outPath, cap, "");
    return FALSE;
}

VH_API void updatesAnswer(BOOL) {
    unsupported("updatesAnswer");
}

VH_API BOOL updatesCheck() {
    unsupported("updatesCheck");
    return FALSE;
}

VH_API int updatesList(VhUpdate*, int) {
    unsupported("updatesList");
    return -1;
}

VH_API int updatesState() {
    unsupported("updatesState");
    return -1;
}

VH_API int updatesStatus(int*) {
    unsupported("updatesStatus");
    return -1;
}
