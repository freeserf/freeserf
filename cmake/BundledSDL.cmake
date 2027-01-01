# SDL3 and SDL3_mixer built together with the game, as static libraries.
# Needed for the web: Emscripten has no port of SDL3_mixer yet, and its port
# of SDL3 has no persistent storage. Each library is taken from vendor/ if it
# is there, else it is downloaded at configure time.

include(FetchContent)

if(NOT CMAKE_VERSION VERSION_LESS 3.24)
  set(BUNDLED_ARGS DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()
if(NOT CMAKE_VERSION VERSION_LESS 3.28)
  list(APPEND BUNDLED_ARGS EXCLUDE_FROM_ALL)
endif()

# FETCHCONTENT_SOURCE_DIR_<name> makes FetchContent use a local directory.
macro(bundled_library NAME VENDOR_DIR URL HASH)
  string(TOUPPER ${NAME} BUNDLED_UPPER)
  if(EXISTS "${PROJECT_SOURCE_DIR}/vendor/${VENDOR_DIR}/CMakeLists.txt" AND
     NOT FETCHCONTENT_SOURCE_DIR_${BUNDLED_UPPER})
    set(FETCHCONTENT_SOURCE_DIR_${BUNDLED_UPPER}
        "${PROJECT_SOURCE_DIR}/vendor/${VENDOR_DIR}")
  endif()
  FetchContent_Declare(${NAME} URL ${URL} URL_HASH SHA256=${HASH}
                       ${BUNDLED_ARGS})
  FetchContent_MakeAvailable(${NAME})
endmacro()

set(BUILD_SHARED_LIBS OFF)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)  # the options below are variables

# SDL3
set(SDL_STATIC ON)
set(SDL_SHARED OFF)
set(SDL_TEST_LIBRARY OFF)
if(EMSCRIPTEN)
  set(SDL_EMSCRIPTEN_PERSISTENT_PATH "${FREESERF_WEB_STORAGE}"
      CACHE STRING "" FORCE)
  # Parts of SDL the game does not use.
  foreach(SUBSYSTEM CAMERA GPU HAPTIC HIDAPI JOYSTICK SENSOR POWER DIALOG TRAY)
    set(SDL_${SUBSYSTEM} OFF)
  endforeach()
endif()
bundled_library(sdl3 SDL
  https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.18.tar.gz
  c4b08b950bd29d83caae0ab8d884298d27046a9d30700fb42841c50992665c90)

# libxmp, the MOD music of the Amiga data. Not its small variant: that one
# does not know the "M!K!" files nor the timing of this music.
set(LIBXMP_DISABLE_DEPACKERS ON)
set(LIBXMP_DISABLE_PROWIZARD ON)
set(BUILD_STATIC ON)
set(BUILD_SHARED OFF)
bundled_library(libxmp libxmp
  https://github.com/libsdl-org/libxmp/archive/75e85f8a5be65f9f95fb946086bee17da158166f.tar.gz
  56d0191149fd289594ff2d735bb4ec5da2a693a38ef36d5cffb2ee9870efee44)
# Lets find_package() of SDL3_mixer succeed: the target exists already.
set(libxmp_DIR "${CMAKE_CURRENT_BINARY_DIR}/libxmp-config")
file(WRITE "${libxmp_DIR}/libxmp-config.cmake" "set(libxmp_FOUND TRUE)\n")

# SDL3_mixer with the formats of the game data only: WAV, and MOD.
foreach(FORMAT AIFF VOC AU FLAC GME MP3 MIDI OPUS VORBIS_STB VORBIS_VORBISFILE
               WAVPACK)
  set(SDLMIXER_${FORMAT} OFF)
endforeach()
set(SDLMIXER_VENDORED OFF)
set(SDLMIXER_DEPS_SHARED OFF)
set(SDLMIXER_STRICT ON)
set(SDLMIXER_MOD_XMP_SHARED OFF)
set(SDLMIXER_TESTS OFF)
set(SDLMIXER_EXAMPLES OFF)
set(SDLMIXER_INSTALL OFF)
bundled_library(sdl3_mixer SDL_mixer
  https://github.com/libsdl-org/SDL_mixer/archive/refs/tags/release-3.2.4.tar.gz
  f2ea848ccdf2f394cd4973ee0f6c482e04511044695cccfd46bab6dcd7f780aa)

# SDL3_ttf, off by default on the web (see ENABLE_SDL3_TTF).
if(ENABLE_SDL3_TTF)
  if(EMSCRIPTEN)
    # FreeType is a port of Emscripten.
    add_compile_options(-sUSE_FREETYPE=1)
    add_link_options(-sUSE_FREETYPE=1)
    add_library(Freetype::Freetype INTERFACE IMPORTED GLOBAL)
    set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
    set(Freetype_DIR "${CMAKE_CURRENT_BINARY_DIR}/freetype-config")
    file(WRITE "${Freetype_DIR}/freetype-config.cmake"
         "set(Freetype_FOUND TRUE)\n")
  endif()
  set(SDLTTF_VENDORED OFF)
  set(SDLTTF_HARFBUZZ OFF)
  set(SDLTTF_PLUTOSVG OFF)
  set(SDLTTF_SAMPLES OFF)
  set(SDLTTF_INSTALL OFF)
  bundled_library(sdl3_ttf SDL_ttf
    https://github.com/libsdl-org/SDL_ttf/archive/refs/tags/release-3.2.2.tar.gz
    ff6b81d3dc39d843cc3ead6dedd68043a79513d266792ea89445547ef4e9b073)
endif()
