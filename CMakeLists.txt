cmake_minimum_required(VERSION 3.21)
project(ViceHook VERSION 0.38.0 LANGUAGES C CXX)

# the upstream release this port follows, and the port's own revision on top of it
set(VICEHOOK_UPSTREAM "0.38.0")
set(VICEHOOK_PORT 1)
option(VICEHOOK_RELEASE_BUILD "a release build, not a developer's" OFF)
if(VICEHOOK_RELEASE_BUILD)
  set(VICEHOOK_RELEASE 1)
else()
  set(VICEHOOK_RELEASE 0)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook for Linux builds for x86-64 Linux only")
endif()

execute_process(COMMAND git rev-parse --short HEAD
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE VICEHOOK_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT VICEHOOK_COMMIT)
  set(VICEHOOK_COMMIT "unknown")
endif()
configure_file(src/core/version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.h @ONLY)

# what PengVIn's own mod builds use: only the entry and the SDK exports are seen, no GNU unique symbols, and a symbol
# left unresolved fails the build instead of the game's start
set(VH_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
set(VH_FLAGS -fvisibility=hidden -fvisibility-inlines-hidden)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  list(APPEND VH_FLAGS -fno-gnu-unique)
endif()

# the parts that need no game and no host: built once, linked into the library and the tests
add_library(vhcore STATIC
  src/core/ini.cpp
  src/core/strings.cpp
  src/overlay/drawlist.cpp
  src/overlay/fonts.cpp
  src/overlay/polygon.cpp
  src/overlay/images.cpp
  src/game/patterns.cpp
  src/game/handlers.cpp
  src/game/paint.cpp
  src/third_party.cpp)
target_include_directories(vhcore PUBLIC src sdk/include third_party ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(vhcore PRIVATE ${VH_WARNINGS} ${VH_FLAGS})

add_library(ViceHook SHARED
  src/entry.cpp
  src/host/host.cpp
  src/core/log.cpp
  src/core/paths.cpp
  src/core/config.cpp
  src/scripts/scripts.cpp
  src/natives/natives.cpp
  src/natives/handlers.cpp
  src/plugins/plugins.cpp
  src/input/input.cpp
  src/input/claims.cpp
  src/overlay/api.cpp
  src/overlay/render.cpp
  src/game/events.cpp
  src/game/menus.cpp
  src/game/owners.cpp
  src/game/state.cpp
  src/game/engine.cpp
  src/game/spawn.cpp
  src/game/memory.cpp
  src/game/raycast.cpp
  src/game/vehparts.cpp
  src/exports/misc.cpp
  src/exports/unsupported.cpp)
target_link_libraries(ViceHook PRIVATE vhcore dl pthread)
target_compile_options(ViceHook PRIVATE ${VH_WARNINGS} ${VH_FLAGS})
target_compile_definitions(ViceHook PRIVATE VICEHOOK_BUILDING)
# soname libViceHook.so: a plugin's DT_NEEDED names it, and the loader finds this copy, already loaded by PengVIn
target_link_options(ViceHook PRIVATE -Wl,-z,defs -Wl,-z,now -Wl,-z,relro)

# only the SDK's exports and PengVIn's entry are seen, not the standard library's templates: a version script made
# from main.h's VH_API lines
file(STRINGS sdk/include/vicehook/main.h VH_API_LINES REGEX "^VH_API ")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS sdk/include/vicehook/main.h)
set(VH_EXPORTS "pengvin_mod_entry;")
foreach(line IN LISTS VH_API_LINES)
  string(REGEX REPLACE "\\(.*" "" head "${line}")
  string(REGEX MATCH "[A-Za-z_][A-Za-z_0-9]*$" name "${head}")
  string(APPEND VH_EXPORTS "\n    ${name};")
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/exports.map "{\n  global:\n    ${VH_EXPORTS}\n  local: *;\n};\n")
target_link_options(ViceHook PRIVATE -Wl,--version-script=${CMAKE_CURRENT_BINARY_DIR}/generated/exports.map)
set_property(TARGET ViceHook APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/generated/exports.map)

# ---- tests ------------------------------------------------------------------------------------------------------
option(VICEHOOK_TESTS "build the offline tests" ON)
if(VICEHOOK_TESTS)
  enable_testing()
  foreach(test core/ini core/strings overlay/drawlist overlay/fonts overlay/polygon overlay/images game/patterns game/handlers game/paint)
    string(REPLACE "/" "_" name ${test})
    add_executable(test_${name} tests/${test}.test.cpp)
    target_link_libraries(test_${name} PRIVATE vhcore)
    target_include_directories(test_${name} PRIVATE tests)
    target_compile_options(test_${name} PRIVATE ${VH_WARNINGS})
    add_test(NAME ${test} COMMAND test_${name} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  endforeach()

  # the library under a stand-in for PengVIn: entry, scripts, natives, drawing and a plugin loaded from plugins/
  add_library(testplugin SHARED tests/support/testplugin.cpp)
  target_include_directories(testplugin PRIVATE sdk/include)
  target_link_libraries(testplugin PRIVATE ViceHook)
  target_link_options(testplugin PRIVATE -Wl,-z,defs)
  # no rpath: the loader has to find libViceHook.so by its soname, among what is loaded already, as in the game
  set_target_properties(testplugin PROPERTIES SKIP_BUILD_RPATH ON)
  add_executable(test_host tests/host/host.test.cpp tests/support/fakehost.cpp)
  target_include_directories(test_host PRIVATE tests third_party sdk/include)
  target_link_libraries(test_host PRIVATE dl pthread)
  target_compile_options(test_host PRIVATE ${VH_WARNINGS})
  add_dependencies(test_host ViceHook testplugin)
  add_test(NAME host COMMAND test_host $<TARGET_FILE:ViceHook> $<TARGET_FILE:testplugin> ${CMAKE_CURRENT_SOURCE_DIR}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

# ---- examples ---------------------------------------------------------------------------------------------------
add_library(hello SHARED examples/hello/hello.cpp)
target_include_directories(hello PRIVATE sdk/include)
target_link_libraries(hello PRIVATE ViceHook)
target_link_options(hello PRIVATE -Wl,-z,defs)
set_target_properties(hello PROPERTIES PREFIX "" OUTPUT_NAME Hello)

# ---- the PengVIn package ----------------------------------------------------------------------------------------
# cmake --install build --prefix dist gives dist/vicehook, the folder that goes into PengVIn's mods folder
set(PKG vicehook)
configure_file(package/mod.toml.in ${CMAKE_CURRENT_BINARY_DIR}/package/mod.toml @ONLY)
install(TARGETS ViceHook LIBRARY DESTINATION ${PKG})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/package/mod.toml package/icon.svg package/README.md DESTINATION ${PKG})
install(DIRECTORY assets/fonts DESTINATION ${PKG})
install(DIRECTORY DESTINATION ${PKG}/plugins)
install(TARGETS hello LIBRARY DESTINATION ${PKG}/examples)
install(DIRECTORY sdk/include/vicehook DESTINATION sdk/include)
# what a plugin links against: -L sdk/lib -lViceHook
install(TARGETS ViceHook LIBRARY DESTINATION sdk/lib)
install(FILES LICENSE NOTICE.md DESTINATION ${PKG})
