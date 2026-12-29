# Keep the runtime files together, separate from CMake's working directory.
include("${CMAKE_CURRENT_LIST_DIR}/widgetwindow/widgetwindow.cmake")
enable_widget_window(pig4)
set(web_dir "${CMAKE_CURRENT_BINARY_DIR}/www")
set_target_properties(pig4 PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${web_dir}"
    QT_WASM_EXTRA_EXPORTED_METHODS "ENV"
    QT_WASM_INITIAL_MEMORY "256MB"
    QT_WASM_MAXIMUM_MEMORY "2GB"
    # Up to six render workers plus Stage3D and TextureStreamer.
    QT_WASM_PTHREAD_POOL_SIZE 8)
configure_file(web/index.html "${web_dir}/index.html" COPYONLY)

# Only the web staging tree uses WebP. Native builds still read the original PNGs.
option(PIG4_WEBP "Use WebP Q95 for WebAssembly materials (requires Qt Image Formats and Pillow)" ON)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(quality 0)
set(codecs Qt6::QJpegPlugin)
if(PIG4_WEBP)
    if(NOT TARGET Qt6::QWebpPlugin)
        message(FATAL_ERROR "Install Qt Image Formats for the WASM kit or use -DPIG4_WEBP=OFF")
    endif()
    list(APPEND codecs Qt6::QWebpPlugin)
    set(quality 95)
endif()
qt_import_plugins(pig4 INCLUDE_BY_TYPE imageformats ${codecs})

set(stage "${CMAKE_CURRENT_BINARY_DIR}/web-assets")
set(manifest "${CMAKE_CURRENT_BINARY_DIR}/web-assets.txt")
set(stamp "${CMAKE_CURRENT_BINARY_DIR}/web-assets.stamp")
list(JOIN game_assets "\n" asset_list)
file(GENERATE OUTPUT "${manifest}" CONTENT "${asset_list}\n")
set(stager "${CMAKE_CURRENT_SOURCE_DIR}/tools/stage_web_assets.py")
add_custom_command(OUTPUT "${stamp}"
    COMMAND "${Python3_EXECUTABLE}" "${stager}" "${manifest}" --quality "${quality}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
    DEPENDS "${stager}" "${manifest}" ${game_assets} web/fonts/NotoSansSC.ttf web/fonts/OFL.txt
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
add_custom_target(web_assets DEPENDS "${stamp}")
add_dependencies(pig4 web_assets)
target_link_options(pig4 PRIVATE
    "--preload-file" "${stage}/assets@/assets"
    "--pre-js" "${CMAKE_CURRENT_SOURCE_DIR}/web/storage.js"
    "-lidbfs.js")
set_property(TARGET pig4 APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/storage.js" "${stamp}")
