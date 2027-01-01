cmake_minimum_required(VERSION 3.14 FATAL_ERROR)

option(ENABLE_SDL3_MIXER "Enable audio support using SDL3_mixer" ON)
option(ENABLE_SDL3_IMAGE "Enable image loading using SDL3_image (only before SDL 3.4)" ON)
if(EMSCRIPTEN)
  set(NATIVE_DEFAULT OFF)
else()
  set(NATIVE_DEFAULT ON)
endif()
option(ENABLE_SDL3_TTF "Enable the TrueType font of the texts using SDL3_ttf" ${NATIVE_DEFAULT})
option(ENABLE_TRANSLATIONS "Enable the translations of the texts using tinygettext (downloaded)" ${NATIVE_DEFAULT})
if(EMSCRIPTEN)
  set(BUNDLED_SDL_DEFAULT ON)
else()
  set(BUNDLED_SDL_DEFAULT OFF)
endif()
option(ENABLE_BUNDLED_SDL "Build SDL3 and SDL3_mixer together with the game" ${BUNDLED_SDL_DEFAULT})

if(ENABLE_BUNDLED_SDL)
  include(BundledSDL)
  set(SDL3_DIR bundled)
  set(SDL3_mixer_DIR bundled)
  if(ENABLE_SDL3_TTF)
    set(SDL3_ttf_DIR bundled)
  endif()
else()
  find_package(SDL3 REQUIRED CONFIG)
endif()
if(SDL3_DIR AND NOT ENABLE_BUNDLED_SDL)
  if(ENABLE_SDL3_MIXER)
    find_package(SDL3_mixer CONFIG)
  endif()
  # SDL loads PNG images itself since version 3.4.
  if(ENABLE_SDL3_IMAGE AND SDL3_VERSION VERSION_LESS 3.4)
    find_package(SDL3_image CONFIG)
  endif()
  if(ENABLE_SDL3_TTF)
    # The static FreeType and libpng of vcpkg link ZLIB::ZLIB, but a static
    # zlib (1.3.2) exports only ZLIB::ZLIBSTATIC.
    find_package(ZLIB QUIET)
    if(TARGET ZLIB::ZLIBSTATIC AND NOT TARGET ZLIB::ZLIB)
      add_library(ZLIB::ZLIB INTERFACE IMPORTED)
      target_link_libraries(ZLIB::ZLIB INTERFACE ZLIB::ZLIBSTATIC)
    endif()
    find_package(SDL3_ttf CONFIG)
  endif()
endif()

if(WIN32)
  add_definitions(/D_CRT_SECURE_NO_WARNINGS /D_SCL_SECURE_NO_WARNINGS)
endif()

# Tools library

set(TOOLS_SOURCES debug.cc
                  log.cc
                  configfile.cc
                  buffer.cc)

set(TOOLS_HEADERS debug.h
                  log.h
                  misc.h
                  configfile.h
                  buffer.h)

add_library(tools STATIC ${TOOLS_SOURCES} ${TOOLS_HEADERS})
target_check_style(tools)

# Game library

set(GAME_SOURCES ai-controller.cc
                 player-controller.cc
                 player-actions.cc
                 human-controller.cc
                 ai.cc
                 ai-core.cc
                 ai-manage.cc
                 ai-rate.cc
                 ai-road.cc
                 ai-want.cc
                 building.cc
                 flag.cc
                 game.cc
                 integrity.cc
                 inventory.cc
                 map.cc
                 map-generator.cc
                 mission.cc
                 player.cc
                 random.cc
                 savegame.cc
                 serf.cc
                 game-manager.cc)

set(GAME_HEADERS ai-controller.h
                 player-controller.h
                 human-controller.h
                 player-actions.h
                 ai.h
                 ai-internal.h
                 building.h
                 flag.h
                 game.h
                 integrity.h
                 inventory.h
                 map.h
                 map-generator.h
                 map-geometry.h
                 mission.h
                 objects.h
                 player.h
                 random.h
                 resource.h
                 savegame.h
                 serf.h
                 game-manager.h)
add_library(game STATIC ${GAME_SOURCES} ${GAME_HEADERS})
target_check_style(game)

# Platform library

set(PLATFORM_SOURCES video.cc
                     audio.cc
                     event_loop.cc)

set(PLATFORM_HEADERS video.h
                     audio.h
                     event_loop.h)

if(SDL3_DIR)
  list(APPEND PLATFORM_SOURCES video-sdl.cc event_loop-sdl.cc)
  list(APPEND PLATFORM_HEADERS video-sdl.h event_loop-sdl.h)
endif()

if(ENABLE_SDL3_MIXER AND SDL3_mixer_DIR)
  list(APPEND PLATFORM_SOURCES audio-sdlmixer.cc)
  list(APPEND PLATFORM_HEADERS audio-sdlmixer.h)
else()
  list(APPEND PLATFORM_SOURCES audio-dummy.cc)
  list(APPEND PLATFORM_HEADERS audio-dummy.h )
endif()

add_library(platform STATIC ${PLATFORM_SOURCES} ${PLATFORM_HEADERS})
target_link_libraries(platform SDL3::SDL3)
if(ENABLE_SDL3_MIXER AND SDL3_mixer_DIR)
  target_link_libraries(platform SDL3_mixer::SDL3_mixer)
endif()
target_check_style(platform)

# Data library

set(DATA_SOURCES intro-amiga.cc
                 intro-dos.cc
                 data.cc
                 data-source-mixed.cc
                 data-source-dos.cc
                 data-source-amiga.cc
                 data-source-legacy.cc
                 data-source-custom.cc
                 tpwm.cc
                 sfx2wav.cc
                 xmi2mid.cc
                 pcm2wav.cc
                 data-source.cc)

set(DATA_HEADERS intro-player.h
                 intro-amiga.h
                 intro-dos.h
                 data.h
                 data-source-mixed.h
                 data-source-dos.h
                 data-source-amiga.h
                 data-source-legacy.h
                 data-source-custom.h
                 tpwm.h
                 sfx2wav.h
                 xmi2mid.h
                 pcm2wav.h
                 data-source.h
                 sprite-file.h
                 font.h)

if(SDL3_image_DIR OR ENABLE_BUNDLED_SDL OR NOT SDL3_VERSION VERSION_LESS 3.4)
  list(APPEND DATA_SOURCES sprite-file-sdl.cc)
else()
  list(APPEND DATA_SOURCES sprite-file-dummy.cc)
endif()

if(ENABLE_SDL3_TTF AND SDL3_ttf_DIR)
  list(APPEND DATA_SOURCES font-sdl.cc)
else()
  list(APPEND DATA_SOURCES font-dummy.cc)
endif()

list(APPEND DATA_HEADERS translation.h)
if(ENABLE_TRANSLATIONS)
  include(Tinygettext)
  list(APPEND DATA_SOURCES translation.cc)
else()
  list(APPEND DATA_SOURCES translation-dummy.cc)
endif()

add_library(data STATIC ${DATA_SOURCES} ${DATA_HEADERS})
# Images and the font of the game's own (resources/), found next to the
# program; from the build tree they are read from the sources.
if(NOT EMSCRIPTEN)
  target_compile_definitions(data PRIVATE
                             FREESERF_RESOURCES_DIR="${PROJECT_SOURCE_DIR}/resources"
                             FREESERF_PO_DIR="${PROJECT_SOURCE_DIR}/po")
endif()
if(ENABLE_TRANSLATIONS)
  target_link_libraries(data tinygettext SDL3::SDL3)
endif()
target_link_libraries(data SDL3::SDL3)
if(SDL3_image_DIR)
  target_link_libraries(data SDL3_image::SDL3_image)
endif()
if(ENABLE_SDL3_TTF AND SDL3_ttf_DIR)
  target_link_libraries(data SDL3::SDL3 SDL3_ttf::SDL3_ttf)
endif()
target_check_style(data)

# FreeSerf executable

set(OTHER_SOURCES pathfinder.cc
                  advanced-box.cc
                  box-frame.cc
                  settings.cc
                  gfx.cc
                  viewport.cc
                  minimap.cc
                  interface.cc
                  gui.cc
                  popup.cc
                  game-init.cc
                  intro.cc
                  notification.cc
                  panel.cc
                  version.cc
                  text-input.cc
                  list.cc
                  command_line.cc)

set(OTHER_HEADERS pathfinder.h
                  intro.h
                  advanced-box.h
                  box-frame.h
                  settings.h
                  gfx.h
                  viewport.h
                  minimap.h
                  interface.h
                  gui.h
                  popup.h
                  game-init.h
                  notification.h
                  panel.h
                  misc.h
                  freeserf_endian.h
                  version.h
                  text-input.h
                  list.h
                  convertor.h
                  command_line.h)

set(FREESERF_SOURCES freeserf.cc ${OTHER_SOURCES})
set(FREESERF_HEADERS freeserf.h ${OTHER_HEADERS})
# The icon of the program: cmake/icon.png (as .icns in the bundle on
# macOS, cmake/icon.ico in the resources of the program on Windows).
if(APPLE)
  include(CreateAppleIcon)
  CreateAppleIcon("${PROJECT_SOURCE_DIR}/cmake/icon.png"
                  "${PROJECT_SOURCE_DIR}/cmake/icon-macos.png" FreeSerf
                  "${CMAKE_CURRENT_BINARY_DIR}/AppIcon" APPLE_ICON_FILES)
  set_source_files_properties(${APPLE_ICON_FILES} PROPERTIES
                              MACOSX_PACKAGE_LOCATION Resources)
  list(APPEND FREESERF_SOURCES ${APPLE_ICON_FILES})
elseif(WIN32)
  configure_file("${PROJECT_SOURCE_DIR}/cmake/freeserf.rc.in"
                 "${CMAKE_CURRENT_BINARY_DIR}/freeserf.rc" @ONLY)
  list(APPEND FREESERF_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/freeserf.rc")
endif()

add_executable(FreeSerf MACOSX_BUNDLE WIN32 ${FREESERF_SOURCES} ${FREESERF_HEADERS})
if(APPLE)
  set_target_properties(FreeSerf PROPERTIES
                        MACOSX_BUNDLE_ICON_FILE "${APPLE_ICON_FILE}")
endif()
target_check_style(FreeSerf)

target_link_libraries(FreeSerf game platform data tools)
if(SDL3_DIR)
  target_link_libraries(FreeSerf SDL3::SDL3)
  if(SDL3_mixer_DIR)
    target_link_libraries(FreeSerf SDL3_mixer::SDL3_mixer)
  endif()
  if(SDL3_image_DIR)
    target_link_libraries(FreeSerf SDL3_image::SDL3_image)
  endif()
  if(SDL3_ttf_DIR)
    target_link_libraries(FreeSerf SDL3_ttf::SDL3_ttf)
  endif()
endif()
if(EMSCRIPTEN)
  target_web_page(FreeSerf)
  return()
endif()
install(TARGETS FreeSerf DESTINATION ".")

# Images and the font of the game's own, next to the program (in the
# bundle resources on macOS).
file(GLOB RESOURCE_FILES "${PROJECT_SOURCE_DIR}/resources/*.png"
                         "${PROJECT_SOURCE_DIR}/resources/*.ttf")
if(APPLE)
  target_sources(FreeSerf PRIVATE ${RESOURCE_FILES})
  set_source_files_properties(${RESOURCE_FILES} PROPERTIES
                              MACOSX_PACKAGE_LOCATION Resources/resources)
else()
  add_custom_command(TARGET FreeSerf POST_BUILD
                     COMMAND ${CMAKE_COMMAND} -E make_directory
                             "$<TARGET_FILE_DIR:FreeSerf>/resources"
                     COMMAND ${CMAKE_COMMAND} -E copy_if_different
                             ${RESOURCE_FILES}
                             "$<TARGET_FILE_DIR:FreeSerf>/resources")
  install(FILES ${RESOURCE_FILES} DESTINATION "resources")
endif()

# The translations of the texts, next to the program (in the bundle
# resources on macOS).
file(GLOB PO_FILES "${PROJECT_SOURCE_DIR}/po/*.po")
if(ENABLE_TRANSLATIONS AND PO_FILES)
  if(APPLE)
    target_sources(FreeSerf PRIVATE ${PO_FILES})
    set_source_files_properties(${PO_FILES} PROPERTIES
                                MACOSX_PACKAGE_LOCATION Resources/po)
  else()
    add_custom_command(TARGET FreeSerf POST_BUILD
                       COMMAND ${CMAKE_COMMAND} -E make_directory
                               "$<TARGET_FILE_DIR:FreeSerf>/po"
                       COMMAND ${CMAKE_COMMAND} -E copy_if_different
                               ${PO_FILES}
                               "$<TARGET_FILE_DIR:FreeSerf>/po")
    install(FILES ${PO_FILES} DESTINATION "po")
  endif()
endif()

# General MIDI SoundFont for the MIDI music of the DOS data: SDL3_mixer
# plays MIDI with FluidSynth, which needs one. TimGM6mb (GPL-2) is
# downloaded at configure time and installed next to the program (into
# the bundle resources on macOS).
option(ENABLE_SOUNDFONT "Download and install the TimGM6mb SoundFont" ON)
if(ENABLE_SOUNDFONT AND ENABLE_SDL3_MIXER AND SDL3_mixer_DIR)
  set(SOUNDFONT_URL "https://raw.githubusercontent.com/musescore/musescore-old/master/mscore/share/sound/TimGM6mb.sf2")
  set(SOUNDFONT_SHA256 "c5378b62028c920cb11e4803327983fee2f2cdff5dc89c708e39da417e51c854")
  set(SOUNDFONT_FILE "${CMAKE_CURRENT_BINARY_DIR}/TimGM6mb.sf2")
  if(EXISTS "${SOUNDFONT_FILE}")
    file(SHA256 "${SOUNDFONT_FILE}" SOUNDFONT_HASH)
  endif()
  if(NOT SOUNDFONT_HASH STREQUAL SOUNDFONT_SHA256)
    message(STATUS "Downloading SoundFont TimGM6mb")
    file(DOWNLOAD "${SOUNDFONT_URL}" "${SOUNDFONT_FILE}" STATUS SOUNDFONT_STATUS)
    file(SHA256 "${SOUNDFONT_FILE}" SOUNDFONT_HASH)
    if(NOT SOUNDFONT_HASH STREQUAL SOUNDFONT_SHA256)
      message(WARNING "Could not download the SoundFont (${SOUNDFONT_STATUS}); "
                      "MIDI music needs one, see README.md")
      file(REMOVE "${SOUNDFONT_FILE}")
    endif()
  endif()

  if(EXISTS "${SOUNDFONT_FILE}")
    set(SOUNDFONT_FILES "${SOUNDFONT_FILE}"
        "${PROJECT_SOURCE_DIR}/cmake/soundfont/TimGM6mb.txt"
        "${PROJECT_SOURCE_DIR}/cmake/soundfont/GPL-2.txt")
    if(APPLE)
      target_sources(FreeSerf PRIVATE ${SOUNDFONT_FILES})
      set_source_files_properties(${SOUNDFONT_FILES} PROPERTIES
                                  MACOSX_PACKAGE_LOCATION Resources)
    else()
      add_custom_command(TARGET FreeSerf POST_BUILD
                         COMMAND ${CMAKE_COMMAND} -E copy_if_different
                                 "${SOUNDFONT_FILE}" "$<TARGET_FILE_DIR:FreeSerf>")
      install(FILES ${SOUNDFONT_FILES} DESTINATION ".")
    endif()
  endif()
endif()

if(WIN32)
  install(CODE [[
                 include(InstallRequiredSystemLibraries)
                 include(BundleUtilities)
                 fixup_bundle("${CMAKE_INSTALL_PREFIX}/$<TARGET_FILE_NAME:FreeSerf>" "" "$<TARGET_FILE_DIR:FreeSerf>")
                 verify_app("${CMAKE_INSTALL_PREFIX}/$<TARGET_FILE_NAME:FreeSerf>")
               ]])
elseif(APPLE)
  # The libraries not of the system (e.g. of Homebrew) are copied into the
  # bundle; the @rpath ones are looked for in the directories of the SDL
  # libraries and of Homebrew. The changed libraries are signed again
  # (ad hoc), arm64 does not load them otherwise.
  set(BUNDLE_LIBRARY_DIRS)
  foreach(LIBRARY SDL3::SDL3 SDL3_mixer::SDL3_mixer SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
    if(TARGET ${LIBRARY})
      list(APPEND BUNDLE_LIBRARY_DIRS "$<TARGET_FILE_DIR:${LIBRARY}>")
    endif()
  endforeach()
  find_program(BREW_COMMAND brew)
  if(BREW_COMMAND)
    execute_process(COMMAND ${BREW_COMMAND} --prefix
                    OUTPUT_VARIABLE BREW_PREFIX
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    list(APPEND BUNDLE_LIBRARY_DIRS "${BREW_PREFIX}/lib")
  endif()
  install(CODE "set(BUNDLE_LIBRARY_DIRS \"${BUNDLE_LIBRARY_DIRS}\")")
  install(CODE [[
                 include(BundleUtilities)
                 set(BU_CHMOD_BUNDLE_ITEMS TRUE)
                 fixup_bundle("${CMAKE_INSTALL_PREFIX}/$<TARGET_BUNDLE_DIR_NAME:FreeSerf>" "" "${BUNDLE_LIBRARY_DIRS}")
                 execute_process(COMMAND codesign --force --deep --sign -
                                         "${CMAKE_INSTALL_PREFIX}/$<TARGET_BUNDLE_DIR_NAME:FreeSerf>"
                                 COMMAND_ERROR_IS_FATAL ANY)
                 verify_app("${CMAKE_INSTALL_PREFIX}/$<TARGET_BUNDLE_DIR_NAME:FreeSerf>")
               ]])
endif()

set(CPACK_RESOURCE_FILE_LICENSE ${PROJECT_SOURCE_DIR}/COPYING)
set(CPACK_PACKAGE_VERSION_MAJOR	${PROJECT_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR	${PROJECT_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH	${PROJECT_VERSION_PATCH})
if(WIN32)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(WIN_ARCH_STRING x64)
  else()
    set(WIN_ARCH_STRING x86)
  endif()
  set(CPACK_GENERATOR "NSIS")
  if("${CMAKE_BUILD_TYPE}" STREQUAL "")
    set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${WIN_ARCH_STRING}-Develop")
  else()
    set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${WIN_ARCH_STRING}-${CMAKE_BUILD_TYPE}")
  endif()
  set(CPACK_PACKAGE_INSTALL_DIRECTORY ${PROJECT_NAME})
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
  set(CPACK_PACKAGE_EXECUTABLES "FreeSerf;FreeSerf")
  # install VC redistributables
  if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(CMAKE_INSTALL_DEBUG_LIBRARIES TRUE)
    set(CMAKE_INSTALL_DEBUG_LIBRARIES_ONLY TRUE)
  endif(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
  include(InstallRequiredSystemLibraries)
elseif(APPLE)
  set(CPACK_GENERATOR "DragNDrop")
  set(CPACK_PACKAGE_FILE_NAME "${CMAKE_PROJECT_NAME}")
  # The icon of the disk image when it is opened.
  set(CPACK_PACKAGE_ICON "${CMAKE_CURRENT_BINARY_DIR}/AppIcon/FreeSerf.icns")
else()
  set(CPACK_SOURCE_PACKAGE_FILE_NAME "${CMAKE_PROJECT_NAME}")
endif()
include(CPack)

# Profiler executable

set(PROFILER_SOURCES profiler.cc
                     version.cc
                     command_line.cc)

set(PROFILER_HEADERS profiler.h
                     version.h
                     command_line.h)

add_executable(profiler ${PROFILER_SOURCES} ${PROFILER_HEADERS})
target_check_style(profiler)
target_link_libraries(profiler game tools)
