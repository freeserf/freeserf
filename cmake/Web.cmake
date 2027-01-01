# Settings of the web build (Emscripten), see README.md.

# Folder with the data files of the original game, packed into index.data.
set(FREESERF_WEB_DATA_DIR "${PROJECT_SOURCE_DIR}/res" CACHE PATH
    "Folder with the game data of the web build")
# Saved games and settings are kept here, in the IndexedDB of the browser.
set(FREESERF_WEB_STORAGE "/storage")

# The game catches its exceptions, e.g. to try the binary save format.
add_compile_options(-fwasm-exceptions)
add_link_options(-fwasm-exceptions)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
  # As fast as -O3 here, with a smaller download.
  add_compile_options(-flto -Os)
  add_link_options(-flto -Os)
endif()

function(target_web_page TARGET)
  file(GLOB DATA_FILES "${FREESERF_WEB_DATA_DIR}/*")
  if(NOT DATA_FILES)
    message(FATAL_ERROR "No game data in ${FREESERF_WEB_DATA_DIR}: copy the "
                        "files of the original game there or set "
                        "FREESERF_WEB_DATA_DIR")
  endif()

  # No -sASYNCIFY: the main loop returns to the browser after each frame.
  target_compile_definitions(${TARGET} PRIVATE
                             FREESERF_WEB_STORAGE="${FREESERF_WEB_STORAGE}")
  target_link_options(${TARGET} PRIVATE
    -sENVIRONMENT=web
    -sALLOW_MEMORY_GROWTH
    -sSTACK_SIZE=1MB
    "SHELL:--preload-file ${FREESERF_WEB_DATA_DIR}@/")
  if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_link_options(${TARGET} PRIVATE "SHELL:--closure 1")
  endif()

  set(WEB_FILES ${DATA_FILES} "${PROJECT_SOURCE_DIR}/web/index.html")
  set(RESOURCES button-advanced.png)
  if(ENABLE_SDL3_TTF)
    list(APPEND RESOURCES settlers.ttf)
  endif()
  foreach(FILE ${RESOURCES})
    set(FILE_PATH "${PROJECT_SOURCE_DIR}/resources/${FILE}")
    list(APPEND WEB_FILES "${FILE_PATH}")
    target_link_options(${TARGET} PRIVATE
      "SHELL:--preload-file ${FILE_PATH}@/resources/${FILE}")
  endforeach()
  if(ENABLE_TRANSLATIONS)
    target_link_options(${TARGET} PRIVATE
      "SHELL:--preload-file ${PROJECT_SOURCE_DIR}/po@/po")
  endif()

  set_target_properties(${TARGET} PROPERTIES
                        OUTPUT_NAME index
                        SUFFIX ".js"
                        LINK_DEPENDS "${WEB_FILES}"
                        RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
  add_custom_command(TARGET ${TARGET} POST_BUILD
                     COMMAND ${CMAKE_COMMAND} -E copy_if_different
                             "${PROJECT_SOURCE_DIR}/web/index.html"
                             "${PROJECT_BINARY_DIR}/index.html")
endfunction()
