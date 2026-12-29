cmake_minimum_required(VERSION 3.16)

project(pig4 VERSION 0.1 LANGUAGES CXX)

# MSVC + Ninja 的 /showIncludes 前缀是本地化的，编码取决于当前控制台代码页：
#   chcp 936   -> GBK 字节
#   chcp 65001 -> UTF-8 字节
# 从终端和 Qt Creator 构建时代码页可能不同，Ninja 只记一种前缀，于是其中一边
# 会静默丢掉头文件依赖（改 .h 不触发重编）。用 launcher 把编译器输出规范成
# 固定 ASCII 前缀，避免依赖具体代码页。
if(MSVC AND NOT DEFINED CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(PIG4_PYTHON NAMES python python3)
    if(PIG4_PYTHON AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/tools/msvc_deps_wrapper.py")
        set(CMAKE_CXX_COMPILER_LAUNCHER
            "${PIG4_PYTHON};${CMAKE_CURRENT_LIST_DIR}/tools/msvc_deps_wrapper.py")
        message(STATUS "MSVC deps wrapper: ${PIG4_PYTHON}")
    endif()
endif()

option(PIG4_DISABLE_CHEATS "Disable Z noclip and X door unlock shortcuts" OFF)
option(PIG4_WINDOWS_CONSOLE "Show a console alongside the Windows game window" ON)

# 只有在 wrapper 生效时才强制 ASCII 前缀；否则保留 CMake 探测值。
if(WIN32 AND MSVC AND
   "${CMAKE_CXX_COMPILER_LAUNCHER}" MATCHES "msvc_deps_wrapper\\.py")
    set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "Note: including file:  ")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "Note: including file:  ")
elseif(WIN32 AND MSVC)
    message(WARNING
        "Python not found or custom compiler launcher in use; "
        "MSVC /showIncludes dependency tracking may be unstable across "
        "console code pages (Qt Creator vs terminal).")
endif()

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

# 单一 Qt target；engine/ 和 game/ 只是源码分层，不拆成两个编译单元。
set(PIG4_SOURCES
    engine/mathbase.h
    engine/transform.h engine/transform.cpp
    engine/structures.h
    engine/occlusionbuffer.h engine/occlusionbuffer.cpp
    engine/render.h engine/render.cpp
    engine/parallel_render.h engine/parallel_render.cpp
    engine/shaders.h
    engine/shader_interface.h engine/span_simd.h
    engine/simd.h engine/simd_clang.h engine/simd_msvc.h
    engine/assetmanager.h engine/assetmanager.cpp
    engine/texturestreamer.h engine/texturestreamer.cpp
    engine/gameobject.h engine/gameobject.cpp
    engine/raytest.h engine/raytest.cpp
    engine/utils.h
    engine/stage3d.h engine/stage3d.cpp

    game/mainwindow.h game/mainwindow.cpp game/mainwindow.ui
    game/gamesession.h game/gamesession.cpp game/gamesession_timeline.cpp
    game/inventorywidget.h game/inventorywidget.cpp
    game/photowidget.h game/photowidget.cpp
    game/playercontroller.h game/playercontroller.cpp
    game/elevatorsystem.h game/elevatorsystem.cpp
    game/storydirector.h game/storydirector.cpp
    game/story/storyplot.h game/story/storyplot.cpp
    game/story/plots/meetshadow.cpp
    game/story/plots/shadowendings.cpp
    game/story/plots/xuyang.cpp
    game/story/plots/labendings.cpp
    game/story/plots/loop.cpp
    game/story/plots/fourthfloor.cpp
    game/debugoverlayinfo.h game/debugoverlayinfo.cpp
    game/gameui.h game/gameui.cpp
    game/dialoguepanel.h game/dialoguepanel.cpp
    game/gameevents.h game/gameevents.cpp
    game/dynamiccodes.h game/dynamiccodes.cpp
    game/clockart.h game/clockart.cpp
    game/textart.h game/textart.cpp
    game/overlayui.h game/overlayui.cpp
    game/optionsui.h game/optionsui.cpp
    game/gamesettings.h game/gamesettings.cpp
    game/titleview.h game/titleview.cpp
    game/endings.h game/endingview.h game/endingview.cpp
    game/castview.h game/castview.cpp
    game/storycatalog.h game/storycatalog.cpp
    game/storyui.h game/storyui.cpp
    game/cgsequence.h game/cgsequence.cpp
    game/savegame.h game/savegame.cpp
    game/saveslot.h game/saveslot.cpp
    game/savetimeline.h game/savetimeline.cpp
    game/mediapool.h game/mediapool.cpp
    game/albumview.h game/albumview.cpp
    game/notesview.h game/notesview.cpp
    game/savecontroller.h game/savecontroller.cpp
    game/map/mapstate.h game/map/mapstate.cpp
    game/map/mapdocument.h game/map/mapdocument.cpp
    game/map/maprender.h game/map/maprender.cpp
    game/map/minimapwidget.h game/map/minimapwidget.cpp
    game/map/mapview.h game/map/mapview.cpp
    game/door.h game/door.cpp
    game/doorsystem.h game/doorsystem.cpp
    game/roommanifest.h game/roommanifest.cpp
    game/buildingmanifest.h game/buildingmanifest.cpp
    game/room.h game/room.cpp
    game/roommanager.h game/roommanager.cpp
    game/roomlighting.h game/roomlighting.cpp
    game/item/item.h game/item/item.cpp
    game/item/itemdb.h game/item/itemdb.cpp
    game/item/itemicons.h game/item/itemicons.cpp
    game/item/itemdrag.h game/item/itemdrag.cpp
    game/item/itemui.h game/item/itemui.cpp
    game/item/diary.h game/item/diary.cpp
    game/item/items/paperitem.h game/item/items/paperitem.cpp
    game/item/items/moonblockitem.h game/item/items/moonblockitem.cpp
    game/item/items/doorcarditem.h game/item/items/doorcarditem.cpp
    game/item/items/magnifieritem.h game/item/items/magnifieritem.cpp
    game/item/items/chestitem.h game/item/items/chestitem.cpp
    game/puzzle/puzzle.h game/puzzle/puzzle.cpp
    game/puzzle/puzzleui.h game/puzzle/puzzleui.cpp
    game/puzzle/shardart.h game/puzzle/shardart.cpp
    game/puzzle/views/keypad/keypadart.h game/puzzle/views/keypad/keypadart.cpp
    game/puzzle/views/keypad/keypadview.h game/puzzle/views/keypad/keypadview.cpp
    game/puzzle/views/keypad/keypadpuzzle.h game/puzzle/views/keypad/keypadpuzzle.cpp
    game/puzzle/views/password/passwordart.h game/puzzle/views/password/passwordart.cpp
    game/puzzle/views/password/passwordkeypadview.h game/puzzle/views/password/passwordkeypadview.cpp
    game/puzzle/views/password/passwordkeypadpuzzle.h game/puzzle/views/password/passwordkeypadpuzzle.cpp
    game/puzzle/views/elevator/elevatorart.h game/puzzle/views/elevator/elevatorart.cpp
    game/puzzle/views/elevator/elevatorpanelview.h game/puzzle/views/elevator/elevatorpanelview.cpp
    game/puzzle/views/elevator/elevatorpuzzle.h game/puzzle/views/elevator/elevatorpuzzle.cpp
    game/puzzle/views/chess/chessart.h game/puzzle/views/chess/chessart.cpp
    game/puzzle/views/chess/chesspuzzleview.h game/puzzle/views/chess/chesspuzzleview.cpp
    game/puzzle/views/chess/chesspuzzle.h game/puzzle/views/chess/chesspuzzle.cpp
    game/puzzle/views/lab/labart.h game/puzzle/views/lab/labart.cpp
    game/puzzle/views/lab/labview.h game/puzzle/views/lab/labview.cpp
    game/puzzle/views/lab/labpuzzle.h game/puzzle/views/lab/labpuzzle.cpp
    game/puzzle/views/lifesong/lifesongart.h game/puzzle/views/lifesong/lifesongart.cpp
    game/puzzle/views/lifesong/lifesongview.h game/puzzle/views/lifesong/lifesongview.cpp
    game/puzzle/views/lifesong/lifesongpuzzle.h game/puzzle/views/lifesong/lifesongpuzzle.cpp
    game/puzzle/views/psw_pool/poolart.h game/puzzle/views/psw_pool/poolart.cpp
    game/puzzle/views/psw_pool/poolkeypadview.h game/puzzle/views/psw_pool/poolkeypadview.cpp
    game/puzzle/views/psw_pool/poolkeypadpuzzle.h game/puzzle/views/psw_pool/poolkeypadpuzzle.cpp
    game/puzzle/views/shard_pink/shardpinkview.h game/puzzle/views/shard_pink/shardpinkview.cpp
    game/puzzle/views/shard_pink/shardpinkpuzzle.h game/puzzle/views/shard_pink/shardpinkpuzzle.cpp
    game/puzzle/views/TV/tvcode.h
    game/puzzle/views/TV/tvart.h game/puzzle/views/TV/tvart.cpp
    game/puzzle/views/TV/tvpuzzle.h game/puzzle/views/TV/tvpuzzle.cpp
    game/puzzle/views/billard/billardart.h game/puzzle/views/billard/billardart.cpp
    game/puzzle/views/billard/billardview.h game/puzzle/views/billard/billardview.cpp
    game/puzzle/views/billard/billardpuzzle.h game/puzzle/views/billard/billardpuzzle.cpp
    game/puzzle/views/dartboard/dartboard.h game/puzzle/views/dartboard/dartboard.cpp
    game/puzzle/views/study/studyart.h game/puzzle/views/study/studyart.cpp
    game/puzzle/views/study/studyview.h game/puzzle/views/study/studyview.cpp
    game/puzzle/views/study/studypuzzle.h game/puzzle/views/study/studypuzzle.cpp
    game/puzzle/views/jiuqiao/jiuqiao.h game/puzzle/views/jiuqiao/jiuqiao.cpp
    game/puzzle/views/jiuqiao/jiuqiaoview.cpp
    game/puzzle/views/gym/gymart.h game/puzzle/views/gym/gymart.cpp
    game/puzzle/views/gym/gymview.h game/puzzle/views/gym/gymview.cpp
    game/puzzle/views/gym/gympuzzle.h game/puzzle/views/gym/gympuzzle.cpp
    game/puzzle/views/handprint/handprintart.h game/puzzle/views/handprint/handprintart.cpp
    game/puzzle/views/handprint/handprintpuzzle.h game/puzzle/views/handprint/handprintpuzzle.cpp
    game/puzzle/views/electro/electroart.h game/puzzle/views/electro/electroart.cpp
    game/puzzle/views/electro/electropanelview.h game/puzzle/views/electro/electropanelview.cpp
    game/puzzle/views/electro/electropuzzle.h game/puzzle/views/electro/electropuzzle.cpp
    game/puzzle/views/doudizhu/doudizhuart.h game/puzzle/views/doudizhu/doudizhuart.cpp
    game/puzzle/views/doudizhu/doudizhuview.h game/puzzle/views/doudizhu/doudizhuview.cpp
    game/puzzle/views/doudizhu/doudizhupuzzle.h game/puzzle/views/doudizhu/doudizhupuzzle.cpp
    game/puzzle/views/news/newsart.h game/puzzle/views/news/newsart.cpp
    game/puzzle/views/news/newsview.h game/puzzle/views/news/newsview.cpp
    game/puzzle/views/news/newspuzzle.h game/puzzle/views/news/newspuzzle.cpp
    game/puzzle/views/6wcolor/colorboardart.h game/puzzle/views/6wcolor/colorboardart.cpp
    game/puzzle/views/6wcolor/colorboardpuzzle.h game/puzzle/views/6wcolor/colorboardpuzzle.cpp
    game/puzzle/views/4wcolor/fourcolorart.h game/puzzle/views/4wcolor/fourcolorart.cpp
    game/puzzle/views/4wcolor/fourcolorview.h game/puzzle/views/4wcolor/fourcolorview.cpp
    game/puzzle/views/4wcolor/fourcolorpuzzle.h game/puzzle/views/4wcolor/fourcolorpuzzle.cpp
    game/puzzle/views/2w_rlud/rludart.h game/puzzle/views/2w_rlud/rludart.cpp
    game/puzzle/views/2w_rlud/rludview.h game/puzzle/views/2w_rlud/rludview.cpp
    game/puzzle/views/2w_rlud/rludpuzzle.h game/puzzle/views/2w_rlud/rludpuzzle.cpp
    game/puzzle/views/4wmoon/moonart.h game/puzzle/views/4wmoon/moonart.cpp
    game/puzzle/views/4wmoon/moonview.h game/puzzle/views/4wmoon/moonview.cpp
    game/puzzle/views/4wmoon/moonpuzzle.h game/puzzle/views/4wmoon/moonpuzzle.cpp
    game/puzzle/views/smileboy/smileboy.h game/puzzle/views/smileboy/smileboy.cpp
    game/puzzle/views/mahjong/mahjong.h game/puzzle/views/mahjong/mahjong.cpp
    game/puzzle/views/stairbattery/stairbattery.h game/puzzle/views/stairbattery/stairbattery.cpp
    game/puzzle/views/computer/computer.h game/puzzle/views/computer/computer.cpp
    game/puzzle/views/loopcount/loopcount.h game/puzzle/views/loopcount/loopcount.cpp
    game/puzzle/views/gas/gaspuzzle.h game/puzzle/views/gas/gaspuzzle.cpp
    game/puzzle/views/hexagram/hexagram.h game/puzzle/views/hexagram/hexagram.cpp
    game/puzzle/views/portraits/portraits.h game/puzzle/views/portraits/portraits.cpp
    game/puzzle/views/deathsong/deathsong.h game/puzzle/views/deathsong/deathsong.cpp
    game/puzzle/views/eyechart/eyechart.h game/puzzle/views/eyechart/eyechart.cpp
    game/puzzle/views/eyechart/eyechartview.h game/puzzle/views/eyechart/eyechartview.cpp
    game/puzzle/views/hexagram/hexagramart.h game/puzzle/views/hexagram/hexagramart.cpp
    game/puzzle/views/cube/cubeart.h game/puzzle/views/cube/cubeart.cpp
    game/puzzle/views/cube/cubeview.h game/puzzle/views/cube/cubeview.cpp
    game/puzzle/views/cube/cubepuzzle.h game/puzzle/views/cube/cubepuzzle.cpp
    game/dev/devhooks.h game/dev/devhooks.cpp
    game/worldstate.h game/worldstate.cpp
    game/predicate.h game/predicate.cpp
    game/main.cpp
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(pig4
        MANUAL_FINALIZATION
        ${PIG4_SOURCES}
    )
else()
    add_executable(pig4 ${PIG4_SOURCES})
endif()

target_include_directories(pig4 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
    ${CMAKE_CURRENT_SOURCE_DIR}/game
    ${CMAKE_CURRENT_SOURCE_DIR}/game/item
    ${CMAKE_CURRENT_SOURCE_DIR}/game/puzzle
    ${CMAKE_CURRENT_SOURCE_DIR}/game/puzzle/views
)
target_link_libraries(pig4 PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)
option(PIG4_FRAME_PROBE "Benchmark room 301 and write frame timings instead of playing" OFF)
if(PIG4_FRAME_PROBE)
    set_property(SOURCE game/main.cpp game/mainwindow.cpp engine/stage3d.cpp
                 APPEND PROPERTY COMPILE_DEFINITIONS PIG4_FRAME_PROBE)
endif()
if(ANDROID OR EMSCRIPTEN)
    target_sources(pig4 PRIVATE game/touchcontrols.h game/touchcontrols.cpp)
    file(GLOB_RECURSE game_assets CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
        assets/cg/* assets/chara/* assets/fonts/* assets/images/* assets/story/*
        assets/items.json assets/hotel/*.json assets/hotel/*.png
        assets/hotel/*_engine.obj assets/hotel/*_engine.mtl assets/hotel/shared/dart.obj)
    list(FILTER game_assets EXCLUDE REGEX "^assets/hotel/dev/")
endif()
if(ANDROID)
    target_sources(pig4 PRIVATE game/cpuaffinityplan.h game/androidcpuaffinity.h game/androidcpuaffinity.cpp
                                game/androidframehints.h game/androidframehints.cpp
                                game/androidvsync.h game/androidvsync.cpp)
    # NDK performance hints require API 33. Keep minSdk 28 and check availability at runtime.
    set_source_files_properties(game/androidframehints.cpp PROPERTIES
        COMPILE_DEFINITIONS __ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__
        COMPILE_OPTIONS -Werror=unguarded-availability)
    target_link_libraries(pig4 PRIVATE android)
    qt_policy(SET QTP0002 NEW)
    # Use Qt's own activity and deployment metadata, but keep the game in landscape.
    set(manifest "${Qt6_DIR}/../../../src/android/templates/AndroidManifest.xml")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    file(READ "${manifest}" manifest_xml)
    # The test build only reads embedded assets and writes private app data.
    string(REPLACE "<!-- %%INSERT_PERMISSIONS -->" "" manifest_xml "${manifest_xml}")
    string(REPLACE "-- %%INSERT_APP_NAME%% --" "泞之翼 2" manifest_xml "${manifest_xml}")
    string(REPLACE "<application" "<application android:appCategory=\"game\" android:icon=\"@mipmap/pig4\""
                   manifest_xml "${manifest_xml}")
    string(REPLACE "android:screenOrientation=\"unspecified\""
                   "android:screenOrientation=\"sensorLandscape\"" manifest_xml "${manifest_xml}")
    set(package_dir "${CMAKE_CURRENT_BINARY_DIR}/android-package")
    file(CONFIGURE OUTPUT "${package_dir}/AndroidManifest.xml" CONTENT "${manifest_xml}" @ONLY)
    configure_file(assets/icon/adaptive.xml "${package_dir}/res/mipmap-anydpi-v26/pig4.xml" COPYONLY)
    configure_file(assets/icon/legacy.png "${package_dir}/res/mipmap-xxxhdpi/pig4.png" COPYONLY)
    set_target_properties(pig4 PROPERTIES
        QT_ANDROID_PACKAGE_NAME "org.pig4.armtest"
        QT_ANDROID_PACKAGE_SOURCE_DIR "${package_dir}"
        QT_ANDROID_MIN_SDK_VERSION 28
    )
    if(PIG4_FRAME_PROBE)
        set_target_properties(pig4 PROPERTIES QT_ANDROID_PACKAGE_NAME "org.pig4.frameprobe")
    endif()

    # Preserve relative OBJ/MTL and story paths in Qt's read-only file system.
    qt_add_resources(pig4 game_assets BIG_RESOURCES PREFIX "/" FILES ${game_assets})
elseif(EMSCRIPTEN)
    include(web/wasm.cmake)
endif()
if(PIG4_DISABLE_CHEATS)
    target_compile_definitions(pig4 PRIVATE PIG4_DISABLE_CHEATS)
endif()

option(PIG4_SPAN_SIMD "Use four-pixel BaseShader spans when a SIMD backend is available" ON)
if(NOT PIG4_SPAN_SIMD)
    set_property(SOURCE engine/parallel_render.cpp engine/render.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS PIG4_DISABLE_SPAN_SIMD=1)
endif()

set(FAST_FP_FILES "engine/parallel_render.cpp")
if(MSVC)
    set_source_files_properties(${FAST_FP_FILES} PROPERTIES COMPILE_FLAGS "/fp:fast")
else()
    set_source_files_properties(${FAST_FP_FILES} PROPERTIES COMPILE_FLAGS "-ffast-math")
endif()

if(WIN32)
    target_sources(pig4 PRIVATE assets/icon/pig4.rc assets/icon/pig4.qrc)
    set_property(SOURCE assets/icon/pig4.rc APPEND PROPERTY OBJECT_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/pig4.ico")
    if(NOT PIG4_WINDOWS_CONSOLE)
        set_target_properties(pig4 PROPERTIES WIN32_EXECUTABLE TRUE)
    elseif(MINGW)
        target_link_options(pig4 PRIVATE -mconsole)
        set_target_properties(pig4 PROPERTIES WIN32_EXECUTABLE FALSE)
    else()
        set_target_properties(pig4 PROPERTIES
            WIN32_EXECUTABLE FALSE
            LINK_FLAGS "/SUBSYSTEM:CONSOLE"
        )
    endif()
endif()

if(${QT_VERSION} VERSION_LESS 6.1.0)
    set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.pig4)
endif()
set_target_properties(pig4 PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
)

include(GNUInstallDirs)
install(TARGETS pig4
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(pig4)
endif()
