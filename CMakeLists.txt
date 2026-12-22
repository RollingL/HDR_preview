cmake_minimum_required(VERSION 3.24)
project(HDRShelf VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui GuiPrivate Network Sql Qml Quick QuickControls2 ShaderTools Test)
find_package(OpenImageIO CONFIG REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)

# --- Core library: image maths and decoding. No user interface. ------------
add_library(hdr_core STATIC
  src/core/color_signature.cpp
  src/core/gpu_image.cpp
  src/core/light_probe.cpp
  src/core/parallel.cpp
  src/core/pixel_math.cpp
  src/core/tile_set.cpp
  src/decode/decode_client.cpp
  src/decode/decode_worker.cpp
  src/decode/image_reader.cpp
  src/decode/rgbe_reader.cpp
  src/decode/shared_buffer.cpp
  src/decode/thumbnail_worker.cpp
)
target_include_directories(hdr_core PUBLIC src/core src/decode)
target_link_libraries(hdr_core PUBLIC Qt6::Core Qt6::Gui OpenImageIO::OpenImageIO)
if(MSVC)
  target_compile_options(hdr_core PUBLIC /utf-8 /W4)
  target_compile_definitions(hdr_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  target_compile_options(hdr_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

# --- Library: the catalogue of folders, assets, tags and collections. ---------
add_library(hdr_library STATIC
  src/library/asset.h
  src/library/asset_list_model.cpp
  src/library/asset_list_model.h
  src/library/folder_scanner.cpp
  src/library/folder_scanner.h
  src/library/folder_watcher.cpp
  src/library/folder_watcher.h
  src/library/legacy_import.cpp
  src/library/legacy_import.h
  src/library/library.cpp
  src/library/library.h
  src/library/thumbnail_service.cpp
  src/library/thumbnail_service.h
)
if(WIN32)
  target_sources(hdr_library PRIVATE
    src/library/eject_notice_win.cpp
    src/library/eject_notice_win.h
    src/library/tree_watch_win.cpp
    src/library/tree_watch_win.h
  )
endif()
target_include_directories(hdr_library PUBLIC src/library)
target_link_libraries(hdr_library PUBLIC hdr_core Qt6::Sql)

# --- Files: copying, the recycle bin, duplicate search. ------------------------
add_library(hdr_files STATIC
  src/files/duplicates.cpp
  src/files/duplicates.h
  src/files/file_operations.cpp
  src/files/file_operations.h
)
target_include_directories(hdr_files PUBLIC src/files)
target_link_libraries(hdr_files PUBLIC hdr_core)

# --- Application ------------------------------------------------------------
qt_add_executable(HDRShelf WIN32
  src/app/app_controller.cpp
  src/app/app_controller.h
  src/app/file_controller.cpp
  src/app/file_controller.h
  src/app/main.cpp
  src/app/preview_renderer.cpp
  src/app/preview_renderer.h
  src/app/controller_test.cpp
  src/app/interface_bench.h
  src/app/interface_test.cpp
  src/app/interface_test_lists.cpp
  src/app/self_test.cpp
  src/app/self_test.h
  src/app/single_instance.cpp
  src/app/single_instance.h
)
set(qml_files AssetGrid Chip ColorMatchButton ColorSet ColorWheel CustomColorPicker Compass DetailPanel DuplicatesDialog ExposureRuler HsButton HsCheckBox HsComboBox HsDialog HsMenu HsMenuItem HsMenuSeparator HsMessage HsProgressBar HsScrollBar HsSlider HsTextField HsToast HsToolTip Icon LibraryPage LightBall Main NameDialog PreviewPage SettingsDialog Sidebar SidebarItem Theme)
list(TRANSFORM qml_files PREPEND src/qml/)
list(TRANSFORM qml_files APPEND .qml)
list(APPEND qml_files src/qml/IconPaths.js)
foreach(file IN LISTS qml_files)
  get_filename_component(name ${file} NAME)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(HDRShelf
  URI HDRShelf
  VERSION 1.0
  OUTPUT_DIRECTORY qml/HDRShelf
  QML_FILES ${qml_files}
  SOURCES src/app/preview_item.cpp src/app/preview_item.h
)
qt_add_resources(HDRShelf "arc_icons"
  PREFIX "/icons"
  BASE "assets/arc"
  FILES assets/arc/HDRShelf.ico assets/arc/app.svg assets/arc/colorWheel.svg
)
qt_add_shaders(HDRShelf "preview_shaders"
  PREFIX "/shaders"
  BASE "src/shaders"
  FILES src/shaders/preview.vert src/shaders/preview.frag src/shaders/sphere.frag
)
target_include_directories(HDRShelf PRIVATE src/app)
target_link_libraries(HDRShelf PRIVATE hdr_library hdr_files Qt6::GuiPrivate Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)
target_compile_definitions(HDRShelf PRIVATE HDRSHELF_VERSION="${PROJECT_VERSION}")
if(WIN32)
  target_sources(HDRShelf PRIVATE assets/arc/app.rc)
  target_include_directories(HDRShelf PRIVATE assets/arc)
  target_link_libraries(HDRShelf PRIVATE dwmapi)
endif()
if(MSVC)
  # CMake merges .manifest sources into the executable (long paths, per-monitor DPI).
  # The manifest carries its own execution level, so the linker must not add one.
  target_sources(HDRShelf PRIVATE src/app/windows.manifest)
  target_link_options(HDRShelf PRIVATE /MANIFESTUAC:NO)
endif()
install(TARGETS HDRShelf RUNTIME DESTINATION .)

# --- Tests --------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  foreach(suite IN ITEMS pixel_math color_signature gpu_image light_probe decode library watcher thumbnails files)
    add_executable(test_${suite} tests/test_${suite}.cpp)
    target_link_libraries(test_${suite} PRIVATE hdr_library hdr_files Qt6::Test)
    add_test(NAME ${suite} COMMAND test_${suite})
    set_tests_properties(${suite} PROPERTIES TIMEOUT 120)
  endforeach()

  # The packaged executable decodes through its own worker process.
  add_test(NAME app_decode COMMAND HDRShelf --self-test)
  set_tests_properties(app_decode PROPERTIES TIMEOUT 60)

  # The QML interface loads without errors (no display needed).
  add_test(NAME app_smoke COMMAND HDRShelf --smoke-test)
  set_tests_properties(app_smoke PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  # Folder tree, excluded sub-folders, shared folder, data folder, clearing.
  add_test(NAME app_controller COMMAND HDRShelf --controller-test)
  set_tests_properties(app_controller PROPERTIES TIMEOUT 120 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  # Mouse and keyboard on the real window: layout, gestures, keyboard focus.
  add_test(NAME app_interface COMMAND HDRShelf --interface-test)
  set_tests_properties(app_interface PROPERTIES TIMEOUT 180 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  # Real GPU rendering compared with the CPU reference. Windows CI machines
  # have no graphics card, so Direct3D's software device stands in there.
  add_test(NAME app_render COMMAND HDRShelf --render-test)
  if(WIN32)
    set_tests_properties(app_render PROPERTIES TIMEOUT 120
      ENVIRONMENT "QT_QPA_PLATFORM=windows;QSG_RHI_PREFER_SOFTWARE_RENDERER=1")
  else()
    set_tests_properties(app_render PROPERTIES TIMEOUT 120)
  endif()
endif()
