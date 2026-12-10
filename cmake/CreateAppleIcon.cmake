# The icon of the macOS bundle.
#
# - FreeSerf.icns for all the versions of macOS, from the rounded icon
#   (cmake/icon-macos.png: the square icon in the shape of the macOS icons,
#   with their margins and shadow; exported by ictool of Icon Composer).
# - Assets.car for macOS 26 and later, which gives the square icon its
#   shape itself: with Xcode 26 or later the square PNG becomes the one
#   layer of an Icon Composer icon (cmake/icon.json) that actool compiles.
#
# CreateAppleIcon(square_png rounded_png name output_dir files_var)
#   files_var: the files to put into the Resources of the bundle.
#   APPLE_ICON_FILE and APPLE_ICON_NAME_ENTRY (parent scope): for
#   Info.plist; the entry CFBundleIconName only with Assets.car.

function(CreateAppleIcon square_png rounded_png name output_dir files_var)
  file(MAKE_DIRECTORY "${output_dir}")

  set(ICONSET_PATH "${output_dir}/${name}.iconset")
  file(MAKE_DIRECTORY "${ICONSET_PATH}")
  foreach(size 16 32 128 256 512)
    math(EXPR size2x "${size} * 2")
    execute_process(COMMAND sips -z ${size} ${size} "${rounded_png}"
                            --out "${ICONSET_PATH}/icon_${size}x${size}.png"
                    OUTPUT_QUIET)
    execute_process(COMMAND sips -z ${size2x} ${size2x} "${rounded_png}"
                            --out "${ICONSET_PATH}/icon_${size}x${size}@2x.png"
                    OUTPUT_QUIET)
  endforeach()
  execute_process(COMMAND iconutil --convert icns "${ICONSET_PATH}"
                          --output "${output_dir}/${name}.icns")
  set(FILES "${output_dir}/${name}.icns")
  set(APPLE_ICON_FILE "${name}.icns" PARENT_SCOPE)
  set(APPLE_ICON_NAME_ENTRY "" PARENT_SCOPE)

  set(ICON_DIR "${output_dir}/${name}.icon")
  set(CAR_DIR "${output_dir}/car")
  file(MAKE_DIRECTORY "${ICON_DIR}/Assets" "${CAR_DIR}")
  configure_file("${square_png}" "${ICON_DIR}/Assets/icon.png" COPYONLY)
  configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/icon.json"
                 "${ICON_DIR}/icon.json" COPYONLY)
  execute_process(COMMAND xcrun actool "${ICON_DIR}"
                          --compile "${CAR_DIR}"
                          --app-icon "${name}"
                          --platform macosx
                          --target-device mac
                          --minimum-deployment-target 11.0
                          --output-partial-info-plist
                            "${CAR_DIR}/partial.plist"
                  RESULT_VARIABLE ACTOOL_RESULT
                  OUTPUT_QUIET ERROR_QUIET)
  if(ACTOOL_RESULT EQUAL 0 AND EXISTS "${CAR_DIR}/Assets.car")
    list(APPEND FILES "${CAR_DIR}/Assets.car")
    set(APPLE_ICON_NAME_ENTRY
        "<key>CFBundleIconName</key><string>${name}</string>" PARENT_SCOPE)
  else()
    message(STATUS "actool cannot compile the icon (Xcode 26 needed): "
                   "macOS 26 shows the icon of FreeSerf.icns")
  endif()
  set(${files_var} ${FILES} PARENT_SCOPE)
endfunction(CreateAppleIcon)
