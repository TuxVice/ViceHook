# Export status

ViceHook for Linux follows ViceHook 0.38.0's SDK (`sdk/include/vicehook/main.h`): every one of its 358 exports is in
`libViceHook.so`, so a plugin built against the SDK always loads. 140 of them work; the other 218 are stubs for
now. `getHookFeature("name")` tells a plugin which is which at run time: 1 works, 0 doesn't here, -1 no such export.
Eight more exports are Linux only (see below).

## What works

| Area | Exports |
| --- | --- |
| Scripts | `scriptRegister`, `scriptRegisterAdditionalThread`, `scriptUnregister`, `scriptWait`, `unloadHandlerRegister` |
| Natives | `nativeInit`, `nativePush64`, `nativeCall`, `nativeExists`, `getNativeCount`, `nativeWatch` |
| Plugins | `getPluginCount`, `getPluginInfo`, `getPluginNeeds`, `getPluginTime`, `pluginsReload`, `requestPluginReload`, `turnPluginOn`, `getModAside` |
| Input | `keyboardHandlerRegister`, `keyboardHandlerUnregister`, `keyIsDown`, `keyToText`, `blockGameInput`, `blockGameKey`, `holdGamePad`, `getPadState`, `getPadKind`, `getMouseState`, the hook keys (`getHookKey`, `setHookKey`, ...), `passHookKeys` |
| Input claims and owners | `inputClaim`, `inputRelease`, `inputConflicts`, `inputClaimsText`, `inputOwnerPush`, `inputOwnerPop`, `inputOwnerIsTop`, `inputOwnerTop` |
| Overlay | `drawRect`, `drawText`, `drawTextFont`, `drawTextStyled`, `drawGameText`, `drawGradient`, `drawLine`, `drawPoly`, `drawImage`, `drawImageFrame`, `drawImagePart`, `drawImagePartSdf`, `drawImageAdd`, `drawBlur`, `beginMask`, `endMask`, `clipBegin`, `clipEnd`, `layerBegin`, `layerEnd`, `layerDraw`, `layerFree`, `createTexture`, `createTextureFromPixels`, `setTexturePixels`, `getImageInfo`, `preloadTextures`, `releaseTexture`, `createFont`, `textStyleCreate`, `getTextWidth`, `getTextWidthFont`, `getTextHeight`, `showNotification`, `gameInView` |
| Events | `eventSubscribe`, `eventUnsubscribe`, `eventEmit` |
| Menu pages | `menuPageAdd`, `menuItemAdd`, `menuItemSet`, `menuItemUse`, `menuItemInfo`, `menuPageInfo`, `menuPageList`, `menuPageOpen`, `menuTakeOpen`, `menuRegistryVersion` |
| Settings files | `configGetInt`, `configGetFloat`, `configGetBool`, `configGetString`, `configSet`, `configVersion`, `modLog`, `configGetStringIn`, `configSetIn`, `configVersionIn`, `modLogIn` |
| The game | `gameState`, `raycast`, `worldToScreen`, `entityOwnerSet`, `entityOwnerGet`, `entitiesOwnedBy` |
| The game, build 1.0.2.1 | `spawnObject`, `spawnPed`, `spawnVehicle`, `giveWeapon`, `worldGetAll`, `worldGetNear`, `poolCapacity`, `scriptSpawnCount`, `scriptSpawnCounts` |
| Vehicle parts and paint, build 1.0.2.1 | `getVehicleParts`, `addVehiclePart`, `removeVehiclePart`, `paintNearest`, `vehiclePaintNearest` |
| Memory and code | `memRead`, `memWrite`, `hookInstall`, `hookRemove`, `patternFind`, `getPatterns`, `getGameBase`, `getGameImage` |
| Linux only: faults, memory and the game's code | `faultGuard`, `memRegion`, `codeAlloc`, `codeProtect`, `codeFree`, `codeWrite` |
| Linux only: the game's window and threads | `getWindowSize`, `getGameTls` |
| About ViceHook | `getHookVersion`, `getHookBuild`, `getHookFeature`, `getGameVersion`, `getGameBuildName`, `gameStoryKnown`, `getLogPath`, `getLayerName`, `logLine`, `setPerfLog` |

## What differs from Windows

- **Plugins** are `.so` files built with this SDK. A plugin's `HMODULE` is its load address (`vhThisModule()`), and
  `ViceHookOnLoad` takes the place of `DllMain`. `.asi` and `.dll` files are listed with error 193 and not loaded.
  A plugin named in `ViceHook.ini` under `[plugins] off` is listed with `VH_PLUGIN_OFF` (Linux only) and not loaded.
- **Faults and the game's code**: a Windows plugin uses `__try` / `__except`, `VirtualQuery`, `VirtualAlloc` and
  `VirtualProtect` around the game. Here, `faultGuard` (or `vhGuard` for a lambda) runs code under PengVIn's fault
  guard, and `memRegion` answers what `VirtualQuery` would, from PengVIn's table of the process's memory. `codeAlloc`
  gives pages within jump reach of the game's code, and `codeWrite` writes into the game's code with its other
  threads stopped. `getWindowSize` gives the window's size in pixels, and `getGameTls` what `__readgsqword(0x58)`
  reads on Windows. These are Linux only, so a plugin that also builds for Windows looks them up with `dlsym`.
- **Hooks**: the game's code is Win64 code, so a detour given to `hookInstall` and the original it calls are declared
  `__attribute__((ms_abi))`. Hooks go through PengVIn's detours, chained with every other mod's.
- **Text** is drawn with the Noto fonts in `fonts/` (Noto Sans SemiBold, ExtraCondensed Black, Condensed Bold,
  SemiCondensed SemiBold, Light, and Noto Serif) in place of Segoe UI, Impact, Bahnschrift and Georgia. `createFont`
  takes a font file, or a family installed in the usual Linux font folders. A Windows family (Segoe UI, Impact,
  Bahnschrift and its cuts, Georgia, and kin such as Arial, Arial Black, Arial Narrow and Times New Roman) is always
  the bundled face that stands in for it, chosen by its weight, so text looks the same on every machine.
- **Masks** clip to the box their grid lets through, with no soft edges. **`drawBlur`** draws its tint alone. A text
  style's **shadow** is not softened. **`drawImagePartSdf`** draws the part tinted, with no distance field shader.
  **`drawGameText`** draws in the style's own font, as the game's fonts aren't there. A polygon whose edges cross is
  filled as a fan.
- **Pictures** are PNG, JPEG, BMP, GIF and TGA (no TIFF). The game's own pictures (`game-preview:`, `game-picture:`)
  are not there.
- **Events**: the game events are `player_spawned`, `player_died`, `entered_vehicle`, `left_vehicle` and
  `wanted_changed`. `mission_started`, `mission_ended`, `save_started` and `save_done` are not raised yet.
- **Input**: the console isn't there yet, so its key (`` ` ``) reaches the game. A plugin switched off after three
  faults is off for this run only.
- **`worldGetAll`** has no pickups (`VH_WORLD_PICKUPS` gives -1).
- **Vehicle parts** call the game's own part functions, as upstream does. PengVIn hands out no native handlers, so
  ViceHook finds them itself in the game's function table, then reads the part functions out of the add-a-part and
  remove-a-part handlers. When that code was changed in memory, it reads them from the game's exe file in PengVIn's
  title folder instead. `ViceHook.log` says which, or why parts are off.

## Stubs

Each of these returns the failure its documentation in `main.h` gives (0, -1, `FALSE`, null, or an empty text), and
its first call is named in `ViceHook.log`.

| Area | Exports |
| --- | --- |
| The game's HUD: objective, hints, notices, subtitles, text cards and prompts | `hudHint`, `hudHintClear`, `hudMessageStatus`, `hudNotice`, `hudNoticeClear`, `hudObjective`, `hudObjectiveClear`, `hudObjectiveGet`, `hudPrompt`, `hudPromptDelete`, `hudPromptFor`, `hudPromptPressed`, `hudPromptShown`, `hudSubtitle`, `hudSubtitleClear`, `hudSubtitleCount`, `hudTextCard`, `hudTextCardClear`, `hudTextCardOpened`, `hudTextCardStatus` |
| Map markers and sprites, and the game's pictures | `mapMarkerAdd`, `mapMarkerAddForEntity`, `mapMarkerColour`, `mapMarkerInfo`, `mapMarkerMove`, `mapMarkerName`, `mapMarkerRemove`, `mapMarkerScale`, `mapMarkerSprite`, `mapSpriteAdd`, `mapSpriteRestore`, `mapSpriteSwap`, `pictureDictionaryLoad`, `uiPictureRestore`, `uiPictureSwap` |
| The game's font atlases | `gameAtlas`, `gameAtlasAt`, `gameAtlasAtError`, `gameAtlasAtGlyph`, `gameAtlasAtIcon`, `gameAtlasError`, `gameAtlasFont`, `gameAtlasGlyph`, `gameAtlasIcon`, `gameAtlasIconName`, `gameAtlasSdf`, `gameAtlasSdfError`, `gameAtlasSdfGlyph` |
| Catalogues, thumbnails, items, awards, prices, shops and the wheel | `awardAdd`, `awardHas`, `awardRemove`, `catalogGet`, `catalogGetError`, `giveItem`, `itemAwardGrant`, `itemCount`, `itemInfoAdd`, `itemInfoHas`, `itemInfoRemove`, `itemPriceAdd`, `itemPriceHas`, `itemPriceRemove`, `shopItemAdd`, `shopItemRemove`, `shopItems`, `thumbGet`, `thumbGetError`, `wardrobeItems`, `wheelItemAdd`, `wheelItemHas`, `wheelItemRemove` |
| Money, outfits, the time-cycle and streaming | `addStoryCash`, `moneyAdd`, `moneyGet`, `outfitApply`, `outfitRelease`, `outfitSave`, `spawnPedOutfit`, `streamFiles`, `timecycleClear`, `timecycleSet`, `timecycleVarClear`, `timecycleVarGet`, `timecycleVarSet` |
| Peds: clothes, body, bones and ammo | `pedAmmo`, `pedAmmoSet`, `pedBody`, `pedBodySet`, `pedBoneRotationClear`, `pedBoneRotationSet`, `pedBoneTransformClear`, `pedBoneTransformSet`, `pedBonesSet`, `pedWorn`, `pedWornEquip`, `pedWornKeys`, `pedWornRemove`, `pedWornRemoveCategories`, `pedsDressed` |
| Vehicles: handling, plates, wheels and pedals | `vehicleHandlingGet`, `vehicleHandlingReset`, `vehicleHandlingSet`, `vehicleModFits`, `vehiclePaintNearest`, `vehiclePartValue`, `vehiclePedal`, `vehiclePlateGet`, `vehiclePlateSet`, `vehicleSirenTraffic`, `vehicleWheels` |
| Weapons' stats, gravity and the camera | `cameraViewMode`, `cameraViewModeSet`, `gravityGet`, `gravityReset`, `gravitySet`, `weaponStatClear`, `weaponStatGet`, `weaponStatSet` |
| The pause menu, settings and alert pages | `alertClose`, `alertOpen`, `alertPoll`, `alertState`, `alertUpdate`, `pauseRowAdd`, `pauseRowInfo`, `pauseRowPass`, `pauseRowRemove`, `settingsRowAdd`, `settingsRowRemove`, `settingsSectionAdd`, `settingsSectionRemove` |
| Saves and the autosave | `autosaveRunning`, `dropHeldSaves`, `holdGameSaves`, `holdPauseSave`, `pauseSavesRefused`, `savesBackup`, `savesCancel`, `savesInfo`, `savesList`, `savesRestore`, `savesState` |
| The story flow and the game's scripts | `flowRun`, `getFlowActiveNodes`, `getFlowState`, `scriptFunctionCall`, `scriptList`, `scriptNativeAs`, `scriptStatics`, `setFlowRunning` |
| The phone | `phoneAppAdd`, `phoneAppBadge`, `phoneAppRemove`, `phoneAppShown`, `phoneCall`, `phoneContacts`, `phoneFocusedApp`, `phoneHomeApps`, `phoneHomeGeneration`, `phoneHomeStatus`, `phoneMessageState`, `phoneMessages`, `phoneReminders`, `phoneScreenOpen`, `phoneScreenShow`, `phoneSimThreads`, `phoneSims`, `phoneThreads` |
| Audio, radio and animated scenes | `animSceneBind`, `animSceneEnter`, `animSceneGet`, `animSceneList`, `animSceneMake`, `animSceneRelease`, `animSceneSet`, `animSceneStart`, `animSceneState`, `audioError`, `audioMove`, `audioPlay`, `audioPlayAt`, `audioPlaying`, `audioState`, `audioStop`, `audioVolume`, `radioStationAdd`, `radioStationIcon`, `radioStationNow`, `radioStationRemove`, `radioStationTune` |
| Textures and text labels of the game's | `textLabelClear`, `textLabelGet`, `textLabelSet`, `textureReplace`, `textureSwapAdd`, `textureSwapReads`, `textureSwapRemove` |
| The game's frame, its fields and functions | `captureScreen`, `captureScreenState`, `gameFieldGet`, `gameFieldInfo`, `gameFieldSet`, `gameFn`, `gameImageSet`, `presentRegister`, `presentSeen`, `presentUnregister` |
| Rpf mods, updates and support bundles | `rpfModInfo`, `rpfModInstall`, `rpfModJobOutput`, `rpfModJobState`, `rpfModList`, `rpfModUninstall`, `supportBundle`, `updatesAnswer`, `updatesCheck`, `updatesList`, `updatesState`, `updatesStatus` |
