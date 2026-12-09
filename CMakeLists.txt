cmake_minimum_required(VERSION 3.21)
project(MoonSpriteNative LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
  add_compile_options(/utf-8)
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/prepare-legacy-reference.py"
  COMMAND_ERROR_IS_FATAL ANY)
option(MOONSPRITE_BUILD_APP "Build the Windows native prototype" ON)
enable_testing()
add_executable(document-pane-layout-tests tests/document_pane_layout_test.cpp)
target_include_directories(document-pane-layout-tests PRIVATE src)
add_executable(isometric-tests tests/isometric_test.cpp)
target_include_directories(isometric-tests PRIVATE src)
add_test(NAME isometric COMMAND isometric-tests)
add_executable(stroke-pixel-lookup-tests tests/stroke_pixel_lookup_test.cpp)
target_include_directories(stroke-pixel-lookup-tests PRIVATE src)
add_test(NAME stroke-pixel-lookup COMMAND stroke-pixel-lookup-tests)
add_executable(tile-repeat-tests tests/tile_repeat_test.cpp)
target_include_directories(tile-repeat-tests PRIVATE src)
add_test(NAME tile-repeat COMMAND tile-repeat-tests)
if(WIN32)
  add_executable(quick-command-preferences-tests tests/quick_command_preferences_test.cpp src/quick_command_preferences.cpp)
  target_include_directories(quick-command-preferences-tests PRIVATE src)
  target_link_libraries(quick-command-preferences-tests PRIVATE windowsapp)
  add_test(NAME quick-command-preferences COMMAND quick-command-preferences-tests)
endif()
add_executable(layer-label-width-tests tests/layer_label_width_test.cpp)
target_include_directories(layer-label-width-tests PRIVATE src)
add_test(NAME layer-label-width COMMAND layer-label-width-tests)
add_executable(relative-luminance-tests tests/relative_luminance_test.cpp)
target_include_directories(relative-luminance-tests PRIVATE src)
add_test(NAME relative-luminance COMMAND relative-luminance-tests)
add_library(moon-core src/history_label_language.cpp src/project_information.cpp src/document_local_history.cpp src/document_tilemap.cpp src/document_layer_move.cpp src/document_layer_groups.cpp src/document_transform.cpp src/animation_transform.cpp src/animation_morph.cpp src/animation_crossfade.cpp src/document_crossfade.cpp src/layer_metadata.cpp src/layer_blend.cpp src/cel_properties.cpp src/cel_thumbnail_pipeline.cpp src/cel_thumbnail.cpp src/document_text.cpp
  src/document.cpp src/document_history_apply.cpp src/document_history_cost.cpp src/document_history_frames.cpp src/document_history_layers.cpp src/document_history_palette.cpp src/document_history_masks.cpp src/document_history_selection.cpp src/document_history_snapshots.cpp src/document_history_resources.cpp src/document_canvas_references.cpp src/document_history_slices.cpp src/document_history_content.cpp src/document_slices.cpp src/document_gradient.cpp src/document_shape.cpp src/document_fill.cpp src/document_raster_edit.cpp src/timeline_interaction.cpp src/sprite_sheet_import.cpp src/sheet_import_task.cpp src/image_resize_task.cpp src/image_scale_detection.cpp src/timeline_model.cpp src/recent_colors.cpp src/layer_compositor.cpp src/menu_catalog.cpp src/raster_snapshot.cpp src/document_snapshot.cpp)
add_executable(tile-repeat-stroke-tests tests/tile_repeat_stroke_test.cpp)
target_link_libraries(tile-repeat-stroke-tests PRIVATE moon-core)
add_test(NAME tile-repeat-stroke COMMAND tile-repeat-stroke-tests)
target_include_directories(moon-core PUBLIC src)
target_sources(moon-core PRIVATE src/document_pixel_format.cpp)

add_executable(document-color-mode-tests tests/document_color_mode_test.cpp)
target_link_libraries(document-color-mode-tests PRIVATE moon-core)
find_program(MOON_NODE_EXECUTABLE node)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME document-pane-layout-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-document-pane-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/document-pane-oracle.txt")
  set_tests_properties(document-pane-layout-oracle PROPERTIES FIXTURES_SETUP document-pane-layout)
  add_test(NAME document-pane-layout-legacy COMMAND document-pane-layout-tests "${CMAKE_CURRENT_BINARY_DIR}/document-pane-oracle.txt")
  set_tests_properties(document-pane-layout-legacy PROPERTIES FIXTURES_REQUIRED document-pane-layout)
endif()
if(MOON_NODE_EXECUTABLE)
  add_test(NAME document-color-mode-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-color-mode-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/color-mode-legacy-oracle.txt")
  set_tests_properties(document-color-mode-oracle PROPERTIES FIXTURES_SETUP document-color-mode-oracle)
  add_test(NAME document-color-mode COMMAND document-color-mode-tests "${CMAKE_CURRENT_BINARY_DIR}/color-mode-legacy-oracle.txt")
  set_tests_properties(document-color-mode PROPERTIES FIXTURES_REQUIRED document-color-mode-oracle)
endif()
target_sources(moon-core PRIVATE src/document_script.cpp)
add_executable(moon-core-tests tests/document_test.cpp)
target_link_libraries(moon-core-tests PRIVATE moon-core)
if(MSVC)
  # document_test main reserves more than 2 MiB for its large stack fixtures.
  # Keep this test-only PE reserve above the measured main frame; production is unchanged.
  target_link_options(moon-core-tests PRIVATE /STACK:4194304)
endif()
add_executable(display-pixels-lifetime-tests tests/display_pixels_lifetime_test.cpp)
target_link_libraries(display-pixels-lifetime-tests PRIVATE moon-core)
add_test(NAME document-transactions COMMAND moon-core-tests)
add_executable(sheet-import-task-tests tests/sheet_import_task_test.cpp)
target_link_libraries(sheet-import-task-tests PRIVATE moon-core)
add_test(NAME sheet-import-task COMMAND sheet-import-task-tests)
add_executable(raster-snapshot-tests tests/raster_snapshot_test.cpp)
target_link_libraries(raster-snapshot-tests PRIVATE moon-core)
add_test(NAME raster-snapshot COMMAND raster-snapshot-tests)
add_executable(document-snapshot-tests tests/document_snapshot_test.cpp)
target_link_libraries(document-snapshot-tests PRIVATE moon-core)
add_test(NAME document-snapshot COMMAND document-snapshot-tests)
add_executable(timeline-interaction-tests tests/timeline_interaction_test.cpp)
target_link_libraries(timeline-interaction-tests PRIVATE moon-core)
add_test(NAME timeline-interaction COMMAND timeline-interaction-tests)
add_executable(panel-docking-tests tests/panel_docking_test.cpp)
target_include_directories(panel-docking-tests PRIVATE src)
add_test(NAME panel-docking COMMAND panel-docking-tests)
add_executable(selection-pattern-brush-tests tests/selection_pattern_brush_test.cpp)
target_link_libraries(selection-pattern-brush-tests PRIVATE moon-core)
add_test(NAME selection-pattern-brush COMMAND selection-pattern-brush-tests)
add_executable(selection-boundary-tests tests/selection_boundary_test.cpp)
target_link_libraries(selection-boundary-tests PRIVATE moon-core)
add_test(NAME selection-boundary COMMAND selection-boundary-tests)
add_executable(pattern-fill-tests tests/pattern_fill_test.cpp)
target_link_libraries(pattern-fill-tests PRIVATE moon-core)
add_test(NAME pattern-fill COMMAND pattern-fill-tests)
add_executable(procedural-fill-tests tests/procedural_fill_test.cpp)
target_link_libraries(procedural-fill-tests PRIVATE moon-core)
add_test(NAME procedural-fill COMMAND procedural-fill-tests)
add_executable(symmetry-model-tests tests/symmetry_model_test.cpp)
target_link_libraries(symmetry-model-tests PRIVATE moon-core)
add_test(NAME symmetry-model COMMAND symmetry-model-tests)
add_library(moon-gif-export src/gif_export.cpp)
target_link_libraries(moon-gif-export PUBLIC moon-core)
add_executable(gif-export-tests tests/gif_export_test.cpp)
target_link_libraries(gif-export-tests PRIVATE moon-gif-export)
add_test(NAME gif-export COMMAND gif-export-tests)
add_executable(color-replacement-tests tests/color_replacement_test.cpp)
target_link_libraries(color-replacement-tests PRIVATE moon-core)
add_test(NAME color-replacement COMMAND color-replacement-tests)
add_executable(floating-document-commands-tests tests/floating_document_commands_test.cpp)
target_link_libraries(floating-document-commands-tests PRIVATE moon-project-reader windowsapp)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME floating-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-document-owned/oracle.json")
  set_tests_properties(floating-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-document-commands)
  add_test(NAME floating-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-document-owned/oracle.json")
  set_tests_properties(floating-document-commands PROPERTIES FIXTURES_REQUIRED floating-document-commands)
  add_test(NAME floating-mask-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-mask-document-owned/oracle.json" mask)
  set_tests_properties(floating-mask-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-mask-document-commands)
  add_test(NAME floating-mask-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-mask-document-owned/oracle.json")
  set_tests_properties(floating-mask-document-commands PROPERTIES FIXTURES_REQUIRED floating-mask-document-commands)
  add_test(NAME floating-cel-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-cel-document-owned/oracle.json" cel)
  set_tests_properties(floating-cel-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-cel-document-commands)
  add_test(NAME floating-cel-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-cel-document-owned/oracle.json")
  set_tests_properties(floating-cel-document-commands PROPERTIES FIXTURES_REQUIRED floating-cel-document-commands)
  add_test(NAME text-selection-delete-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/text-delete-owned/oracle.json" text-delete)
  set_tests_properties(text-selection-delete-oracle PROPERTIES FIXTURES_SETUP text-selection-delete)
  add_test(NAME text-selection-delete COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/text-delete-owned/oracle.json")
  set_tests_properties(text-selection-delete PROPERTIES FIXTURES_REQUIRED text-selection-delete)
  add_test(NAME floating-text-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-text-document-owned/oracle.json" text)
  set_tests_properties(floating-text-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-text-document-commands)
  add_test(NAME floating-text-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-text-document-owned/oracle.json")
  set_tests_properties(floating-text-document-commands PROPERTIES FIXTURES_REQUIRED floating-text-document-commands)
  add_test(NAME floating-free-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-free-document-owned/oracle.json" free)
  set_tests_properties(floating-free-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-free-document-commands)
  add_test(NAME floating-free-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-free-document-owned/oracle.json")
  set_tests_properties(floating-free-document-commands PROPERTIES FIXTURES_REQUIRED floating-free-document-commands)
  add_test(NAME floating-tile-document-commands-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-floating-document-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/floating-tile-document-owned/oracle.json" tile)
  set_tests_properties(floating-tile-document-commands-oracle PROPERTIES FIXTURES_SETUP floating-tile-document-commands)
  add_test(NAME floating-tile-document-commands COMMAND floating-document-commands-tests "${CMAKE_CURRENT_BINARY_DIR}/floating-tile-document-owned/oracle.json")
  set_tests_properties(floating-tile-document-commands PROPERTIES FIXTURES_REQUIRED floating-tile-document-commands)
endif()
add_executable(image-scale-detection-tests tests/image_scale_detection_test.cpp)
target_link_libraries(image-scale-detection-tests PRIVATE moon-core)
add_test(NAME image-scale-detection COMMAND image-scale-detection-tests)
add_executable(image-resize-task-tests tests/image_resize_task_test.cpp)
target_link_libraries(image-resize-task-tests PRIVATE moon-core)
add_test(NAME image-resize-task COMMAND image-resize-task-tests)
add_executable(image-resize-tests tests/image_resize_test.cpp)
target_link_libraries(image-resize-tests PRIVATE moon-core)
add_test(NAME image-resize COMMAND image-resize-tests)
add_executable(color-adjustment-tests tests/color_adjustment_test.cpp)
target_link_libraries(color-adjustment-tests PRIVATE moon-core)
add_test(NAME color-adjustment COMMAND color-adjustment-tests)
add_executable(palette-extraction-tests tests/palette_extraction_test.cpp)
target_link_libraries(palette-extraction-tests PRIVATE moon-core)
add_test(NAME palette-extraction COMMAND palette-extraction-tests)
add_executable(eyedropper-tests tests/eyedropper_test.cpp)
target_link_libraries(eyedropper-tests PRIVATE moon-core)
add_test(NAME eyedropper COMMAND eyedropper-tests)
if(WIN32)
  add_executable(native-document-launch-tests tests/native_document_launch_test.cpp)
  target_include_directories(native-document-launch-tests PRIVATE src)
  target_link_libraries(native-document-launch-tests PRIVATE user32)
  add_test(NAME native-document-launch COMMAND native-document-launch-tests "${CMAKE_CURRENT_BINARY_DIR}/native-launch-test-owned")
  add_library(moon-pattern-import src/pattern_brush_import.cpp src/pattern_brush_library.cpp src/pattern_webp_import.cpp src/image_decode.cpp src/canvas_reference_image.cpp)
  target_sources(moon-pattern-import PRIVATE src/background_preset_decode.cpp)
  set(PATTERN_SKIA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.cache/skia-m124" CACHE PATH "Existing Skia dependency for WebP brush decoder")
  target_include_directories(moon-pattern-import PUBLIC src PRIVATE "${PATTERN_SKIA_ROOT}")
  target_link_libraries(moon-pattern-import PUBLIC moon-core "${PATTERN_SKIA_ROOT}/out/Release-x64/skia.lib" opengl32 fontsub user32 gdi32)
  add_executable(pattern-extra-formats-tests tests/pattern_extra_formats_test.cpp)
  target_link_libraries(pattern-extra-formats-tests PRIVATE moon-pattern-import)
  add_test(NAME pattern-extra-formats COMMAND pattern-extra-formats-tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/pattern-extra-formats")
  target_link_libraries(moon-pattern-import PUBLIC "${PATTERN_SKIA_ROOT}/out/Release-x64/svg.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/skresources.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/skshaper.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/skunicode.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/harfbuzz.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/icu.lib" "${PATTERN_SKIA_ROOT}/out/Release-x64/expat.lib")
  target_compile_definitions(moon-pattern-import PRIVATE NOMINMAX)
  target_link_libraries(moon-pattern-import PUBLIC ole32 windowscodecs runtimeobject)
  add_executable(pattern-brush-library-tests tests/pattern_brush_library_test.cpp)
  target_link_libraries(pattern-brush-library-tests PRIVATE moon-pattern-import)
  add_test(NAME pattern-brush-library COMMAND pattern-brush-library-tests "${CMAKE_CURRENT_BINARY_DIR}/pattern-brush-library-fixture")
  add_executable(pattern-brush-import-tests tests/pattern_brush_import_test.cpp)
  target_link_libraries(pattern-brush-import-tests PRIVATE moon-pattern-import moon-core)
  add_test(NAME pattern-brush-import COMMAND pattern-brush-import-tests "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/assets/tool-icons/tool-fill.png")
  add_library(moon-skin src/skin_assets.cpp src/theme_atlas.cpp)
  target_include_directories(moon-skin PUBLIC src)
  target_compile_definitions(moon-skin PRIVATE NOMINMAX)
  target_link_libraries(moon-skin PUBLIC ole32 windowscodecs xmllite shlwapi)
  add_executable(moon-skin-tests tests/skin_assets_test.cpp)
  target_link_libraries(moon-skin-tests PRIVATE moon-skin)
  add_test(NAME skin-assets COMMAND moon-skin-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/skin-sample/button.png")
  add_executable(moon-theme-tests tests/theme_atlas_test.cpp)
  target_link_libraries(moon-theme-tests PRIVATE moon-skin)
  add_test(NAME theme-atlas COMMAND moon-theme-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/themes/moonsprite-template/theme.xml")
endif()

if(MOONSPRITE_BUILD_APP AND NOT WIN32)
  message(FATAL_ERROR "The first desktop target is Windows; core tests are portable.")
endif()
# Windows codecs and services do not require creating the desktop/UI targets.
if(WIN32)
  set(DEPS "${CMAKE_CURRENT_SOURCE_DIR}/.cache" CACHE PATH "Read-only native dependency source root")
  set(SNAPPY_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(SNAPPY_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
  set(SNAPPY_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory("${DEPS}/snappy-1.2.2" deps/snappy EXCLUDE_FROM_ALL)
  set(HAVE_SNAPPY ON CACHE INTERNAL "Pinned Snappy target" FORCE)
  set(LEVELDB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(LEVELDB_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
  set(LEVELDB_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory("${DEPS}/leveldb-1.23" deps/leveldb EXCLUDE_FROM_ALL)
  add_library(moon-legacy-browser STATIC src/legacy_browser_storage.cpp)
  target_include_directories(moon-legacy-browser PUBLIC src PRIVATE "${DEPS}/leveldb-1.23")
  target_compile_definitions(moon-legacy-browser PRIVATE NOMINMAX)
  target_link_libraries(moon-legacy-browser PRIVATE leveldb)
  add_executable(legacy-browser-storage-tests tests/legacy_browser_storage_test.cpp src/extension_storage.cpp src/native_home_import.cpp src/editor_preferences_import.cpp src/quick_command_preferences.cpp src/native_tool_import.cpp src/legacy_tool_normalizer.cpp)
  target_include_directories(legacy-browser-storage-tests PRIVATE src "${DEPS}/leveldb-1.23")
  target_link_libraries(legacy-browser-storage-tests PRIVATE moon-legacy-browser moon-project-reader moon-pattern-import leveldb moon-winrt-platform windowsapp advapi32)
  add_test(NAME legacy-browser-storage COMMAND legacy-browser-storage-tests)
  add_executable(legacy-preference-import-tests tests/legacy_preference_import_test.cpp src/editor_preferences_import.cpp src/native_home_import.cpp src/quick_command_preferences.cpp src/native_tool_import.cpp src/legacy_tool_normalizer.cpp)
  target_include_directories(legacy-preference-import-tests PRIVATE src)
  target_link_libraries(legacy-preference-import-tests PRIVATE moon-winrt-platform moon-recovery moon-project-reader windowsapp advapi32)
  if(MOON_NODE_EXECUTABLE)
    add_test(NAME legacy-preference-import-oracle COMMAND "${MOON_NODE_EXECUTABLE}" --experimental-vm-modules "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-preference-import-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/preference-import-oracle.json")
    set_tests_properties(legacy-preference-import-oracle PROPERTIES FIXTURES_SETUP preference-import-data)
    add_test(NAME legacy-preference-import COMMAND legacy-preference-import-tests "${CMAKE_CURRENT_BINARY_DIR}/preference-import-oracle.json")
    set_tests_properties(legacy-preference-import PROPERTIES FIXTURES_REQUIRED preference-import-data)
  endif()
  set(SKIA_DIR "${DEPS}/skia-m124" CACHE PATH "Pinned Skia bundle")
  set(SKIA_OPENGL_LIBRARY opengl32 CACHE STRING "Windows SDK OpenGL import library" FORCE)
  set(LAF_BACKEND skia CACHE STRING "" FORCE)
  set(LAF_WITH_TESTS OFF CACHE BOOL "" FORCE)
  set(LAF_WITH_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(LAF_WITH_CLIP ON CACHE BOOL "" FORCE)
  set(LAF_WITH_IME ON CACHE BOOL "" FORCE)
  set(FMT_TEST OFF CACHE BOOL "" FORCE)
  set(FMT_DOC OFF CACHE BOOL "" FORCE)
  set(OBSERVABLE_TESTS OFF CACHE BOOL "" FORCE)
  if(MOONSPRITE_BUILD_APP AND NOT EXISTS "${DEPS}/laf/CMakeLists.txt")
    message(FATAL_ERROR "Run scripts/bootstrap.ps1 first")
  endif()
  set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  add_subdirectory("${DEPS}/zlib" deps/zlib EXCLUDE_FROM_ALL)
  add_library(moon-atomic-file STATIC src/system_atomic_file.cpp)
  target_include_directories(moon-atomic-file PUBLIC src)
  target_compile_definitions(moon-atomic-file PRIVATE NOMINMAX)
  target_link_libraries(moon-pattern-import PRIVATE moon-atomic-file)
  add_library(moon-brush-preferences STATIC src/brush_preference_write.cpp)
  target_include_directories(moon-brush-preferences PUBLIC src)
  target_compile_definitions(moon-brush-preferences PRIVATE NOMINMAX)
  target_link_libraries(moon-brush-preferences PUBLIC moon-atomic-file PRIVATE bcrypt)
  add_library(moon-project-reader src/animation_settings.cpp src/layer_quick_actions.cpp src/project_reader.cpp src/project_manifest.cpp src/project_import.cpp src/project_encode.cpp src/project_raster_encode.cpp src/project_file.cpp src/project_preview.cpp)
  add_library(moon-raster-io STATIC src/image_export.cpp src/frame_png_export.cpp src/webp_export.cpp src/animation_layer_export.cpp src/background_preset_library.cpp src/sprite_sheet.cpp src/palette_image_import.cpp src/palette_adobe_import.cpp src/palette_import.cpp src/palette_library.cpp src/palette_clipboard.cpp)
  target_include_directories(moon-raster-io PUBLIC src PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  target_compile_definitions(moon-raster-io PRIVATE NOMINMAX)
  add_library(moon-recovery STATIC src/recovery_codec.cpp src/recovery_scheduler.cpp src/recovery_store.cpp src/recovery_catalog.cpp src/recovery_preferences.cpp)
  target_include_directories(moon-recovery PUBLIC src PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  target_compile_definitions(moon-recovery PRIVATE NOMINMAX)
  add_library(moon-timelapse-io STATIC src/timelapse_library.cpp src/timelapse_images.cpp src/timelapse_video.cpp)
  target_include_directories(moon-timelapse-io PUBLIC src PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  target_compile_definitions(moon-timelapse-io PRIVATE NOMINMAX)
  target_include_directories(moon-raster-io PRIVATE "${PATTERN_SKIA_ROOT}")
  target_link_libraries(moon-raster-io PUBLIC moon-core PRIVATE moon-atomic-file moon-gif-export zlibstatic windowsapp runtimeobject "${PATTERN_SKIA_ROOT}/out/Release-x64/skia.lib" opengl32 fontsub user32 gdi32 ole32 windowscodecs)
  target_link_libraries(moon-recovery PUBLIC moon-core PRIVATE moon-atomic-file zlibstatic moon-winrt-platform)
  target_link_libraries(moon-timelapse-io PUBLIC moon-core PRIVATE moon-raster-io zlibstatic ole32 windowscodecs mfplat mfreadwrite mfuuid moon-vpx moon-webm)
  target_link_libraries(moon-project-reader PRIVATE moon-atomic-file moon-raster-io moon-recovery moon-timelapse-io)
  target_sources(moon-project-reader PRIVATE src/psd_import.cpp src/psd_export.cpp)
  target_sources(moon-project-reader PRIVATE src/image_save.cpp)
  target_sources(moon-project-reader PRIVATE src/legacy_data_handoff.cpp)
  target_link_libraries(moon-project-reader PRIVATE moon-legacy-browser)
  target_link_libraries(moon-project-reader PRIVATE bcrypt advapi32)
  add_executable(legacy-data-handoff-tests tests/legacy_data_handoff_test.cpp)
  target_include_directories(legacy-data-handoff-tests PRIVATE src)
  target_compile_definitions(legacy-data-handoff-tests PRIVATE NOMINMAX)
  target_link_libraries(legacy-data-handoff-tests PRIVATE moon-project-reader moon-pattern-import bcrypt advapi32)
  add_test(NAME legacy-data-handoff COMMAND legacy-data-handoff-tests legacy-data-handoff-owned)






  add_library(moon-local-history STATIC
    src/local_history_archive.cpp
    src/local_history_policy.cpp
    src/local_history_store.cpp
    src/local_history_restore.cpp
    src/local_history_committed.cpp
    src/local_history_hydration.cpp
    src/local_history_persistence.cpp
    src/local_history_generation.cpp
    src/local_history_recording.cpp
    src/local_history_diff.cpp
    src/local_history_budget.cpp
    src/local_history_session.cpp
    src/local_history_cost.cpp
    src/local_history_resource_cost.cpp
    src/local_history_raster_cost.cpp
  )
  target_include_directories(moon-local-history PUBLIC src)
  target_compile_definitions(moon-local-history PRIVATE NOMINMAX)
  target_link_libraries(moon-local-history PUBLIC moon-core PRIVATE moon-project-reader windowsapp runtimeobject)
  add_executable(local-history-cost-tests tests/local_history_cost_test.cpp)
  target_link_libraries(local-history-cost-tests PRIVATE moon-local-history)
  add_test(NAME local-history-cost COMMAND local-history-cost-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-committed-fixtures")
  add_executable(local-history-budget-tests tests/local_history_budget_test.cpp)
  target_link_libraries(local-history-budget-tests PRIVATE moon-local-history)
  add_test(NAME local-history-budget COMMAND local-history-budget-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-committed-fixtures")
  add_executable(local-history-hydration-tests tests/local_history_hydration_test.cpp)
  target_link_libraries(local-history-hydration-tests PRIVATE moon-local-history)
  add_test(NAME local-history-hydration COMMAND local-history-hydration-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-committed-fixtures")
  add_executable(local-history-persistence-tests tests/local_history_persistence_test.cpp)
  target_link_libraries(local-history-persistence-tests PRIVATE moon-local-history)
  add_test(NAME local-history-persistence COMMAND local-history-persistence-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-persistence-fixtures.json" "${CMAKE_CURRENT_BINARY_DIR}/local-history-fixtures" "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/history-persistence-owned")
  add_executable(local-history-committed-tests tests/local_history_committed_test.cpp)
  target_link_libraries(local-history-committed-tests PRIVATE moon-local-history)
  add_test(NAME local-history-committed COMMAND local-history-committed-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-committed-fixtures")
  if(NOT MOONSPRITE_BUILD_APP)
    # Same pinned ICU binary used by laf/Skia, without instantiating laf or UI.
    add_library(icu STATIC IMPORTED)
    set_target_properties(icu PROPERTIES IMPORTED_LOCATION "${SKIA_DIR}/out/Release-x64/icu.lib")
  endif()
  target_link_libraries(moon-project-reader PRIVATE icu)
  add_executable(local-history-policy-tests tests/local_history_policy_test.cpp)
  target_link_libraries(local-history-policy-tests PRIVATE moon-local-history)
  add_test(NAME local-history-policy COMMAND local-history-policy-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-policy-fixtures.json" "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/history-store-owned")
  add_executable(local-history-archive-tests tests/local_history_archive_test.cpp)
  target_link_libraries(local-history-archive-tests PRIVATE moon-local-history)
  add_test(NAME local-history-archive COMMAND local-history-archive-tests "${CMAKE_CURRENT_BINARY_DIR}/local-history-fixtures")
  add_executable(loop-playback-contract-tests tests/loop_playback_contract_test.cpp)
  target_link_libraries(loop-playback-contract-tests PRIVATE moon-core windowsapp)
  add_test(NAME loop-playback-legacy-fixture COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-loop-playback-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/loop-playback-owned/oracle.json")
  set_tests_properties(loop-playback-legacy-fixture PROPERTIES FIXTURES_SETUP loop_playback_oracle)
  add_test(NAME loop-playback-contract COMMAND loop-playback-contract-tests "${CMAKE_CURRENT_BINARY_DIR}/loop-playback-owned/oracle.json")
  set_tests_properties(loop-playback-contract PROPERTIES FIXTURES_REQUIRED loop_playback_oracle)
  add_executable(save-compatibility-tests tests/save_compatibility_test.cpp)
  target_link_libraries(save-compatibility-tests PRIVATE moon-project-reader moon-pattern-import windowsapp)
  add_test(NAME save-compatibility-legacy-fixture COMMAND node "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-save-compatibility-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/save-policy-owned/oracle.json")
  set_tests_properties(save-compatibility-legacy-fixture PROPERTIES FIXTURES_SETUP save_compatibility_oracle)
  add_test(NAME save-compatibility COMMAND save-compatibility-tests "${CMAKE_CURRENT_BINARY_DIR}/save-policy-owned/oracle.json")
  set_tests_properties(save-compatibility PROPERTIES FIXTURES_REQUIRED save_compatibility_oracle)
  add_executable(image-save-tests tests/image_save_test.cpp)
  target_link_libraries(image-save-tests PRIVATE moon-project-reader moon-pattern-import)
  add_test(NAME image-save COMMAND image-save-tests)
  add_executable(brush-preference-write-tests tests/brush_preference_write_test.cpp)
  target_link_libraries(brush-preference-write-tests PRIVATE moon-brush-preferences)
  add_test(NAME brush-preference-write COMMAND brush-preference-write-tests)
  add_executable(captured-save-tests tests/captured_save_test.cpp)
  target_link_libraries(captured-save-tests PRIVATE moon-project-reader moon-atomic-file)
  add_test(NAME captured-save COMMAND captured-save-tests)
  add_executable(large-image-import-tests tests/large_image_import_test.cpp)
  target_link_libraries(large-image-import-tests PRIVATE moon-project-reader moon-pattern-import zlibstatic)
  target_link_options(large-image-import-tests PRIVATE /STACK:4194304)
  add_test(NAME large-image-import COMMAND large-image-import-tests)
  add_executable(psd-export-tests tests/psd_export_test.cpp)
  target_link_libraries(psd-export-tests PRIVATE moon-project-reader)
  add_test(NAME psd-export COMMAND psd-export-tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/psd-import" "${CMAKE_CURRENT_BINARY_DIR}/psd-export-test-owned")
  add_executable(psd-import-tests tests/psd_import_test.cpp)
  target_link_libraries(psd-import-tests PRIVATE moon-project-reader)
  add_test(NAME psd-import COMMAND psd-import-tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/psd-import")
  set(MOON_VPX_ROOT "${DEPS}/libvpx-1.15.2")
  set(MOON_VPX_LIBRARY "${CMAKE_CURRENT_SOURCE_DIR}/build/libvpx/x64/Release/vpxmt.lib" CACHE FILEPATH "Pinned existing WebM encoder archive")
  if(NOT EXISTS "${MOON_VPX_LIBRARY}")
    message(FATAL_ERROR "Run pwsh -File scripts/bootstrap-video.ps1 for the pinned WebM encoder")
  endif()
  add_library(moon-vpx STATIC IMPORTED)
  set_target_properties(moon-vpx PROPERTIES IMPORTED_LOCATION "${MOON_VPX_LIBRARY}" INTERFACE_INCLUDE_DIRECTORIES "${MOON_VPX_ROOT}")
  set(MOON_WEBM_ROOT "${MOON_VPX_ROOT}/third_party/libwebm")
  add_library(moon-webm STATIC "${MOON_WEBM_ROOT}/mkvmuxer/mkvmuxer.cc" "${MOON_WEBM_ROOT}/mkvmuxer/mkvmuxerutil.cc" "${MOON_WEBM_ROOT}/mkvmuxer/mkvwriter.cc")
  target_include_directories(moon-webm PUBLIC "${MOON_WEBM_ROOT}")
  add_executable(timelapse-video-tests tests/timelapse_video_test.cpp)
  target_link_libraries(timelapse-video-tests PRIVATE moon-project-reader mfplat mfreadwrite mfuuid moon-vpx moon-webm)
  target_sources(timelapse-video-tests PRIVATE "${MOON_WEBM_ROOT}/mkvparser/mkvparser.cc" "${MOON_WEBM_ROOT}/mkvparser/mkvreader.cc")
  add_test(NAME timelapse-video COMMAND timelapse-video-tests)
  add_executable(timelapse-tests tests/timelapse_test.cpp)
  target_link_libraries(timelapse-tests PRIVATE moon-project-reader zlibstatic)
  add_test(NAME timelapse COMMAND timelapse-tests)
  add_executable(timelapse-restore-tests tests/timelapse_restore_test.cpp)
  target_link_libraries(timelapse-restore-tests PRIVATE moon-project-reader)
  add_test(NAME timelapse-restore COMMAND timelapse-restore-tests)
  target_compile_definitions(moon-project-reader PRIVATE NOMINMAX)
  target_include_directories(moon-project-reader PUBLIC src PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  target_include_directories(moon-project-reader PRIVATE "${PATTERN_SKIA_ROOT}")
  target_link_libraries(moon-project-reader PRIVATE "${PATTERN_SKIA_ROOT}/out/Release-x64/skia.lib" opengl32 fontsub user32 gdi32 ole32 windowscodecs)
  target_link_libraries(moon-project-reader PRIVATE zlibstatic windowsapp runtimeobject moon-gif-export PUBLIC moon-core)
  add_executable(gif-import-tests tests/gif_import_test.cpp)
  target_link_libraries(gif-import-tests PRIVATE moon-pattern-import moon-project-reader)
  add_test(NAME gif-import COMMAND gif-import-tests "${CMAKE_CURRENT_BINARY_DIR}/gif-import-test-owned")
  add_executable(image-sequence-import-tests tests/image_sequence_import_test.cpp)
  target_link_libraries(image-sequence-import-tests PRIVATE moon-project-reader moon-pattern-import)
  add_test(NAME image-sequence-import COMMAND image-sequence-import-tests "${CMAKE_CURRENT_BINARY_DIR}/image-sequence-test-owned")
  add_executable(animation-settings-tests tests/animation_settings_test.cpp)
  target_link_libraries(animation-settings-tests PRIVATE moon-project-reader)
  add_test(NAME animation-settings COMMAND animation-settings-tests)
  add_executable(layer-quick-actions-tests tests/layer_quick_actions_test.cpp)
  target_link_libraries(layer-quick-actions-tests PRIVATE moon-project-reader)
  add_test(NAME layer-quick-actions COMMAND layer-quick-actions-tests)
  target_sources(moon-project-reader PRIVATE src/recent_project_preview.cpp)
  add_executable(recent-preview-tests tests/recent_preview_test.cpp)
  if(MSVC)
    target_link_options(recent-preview-tests PRIVATE /STACK:8388608)
  endif()
  target_link_libraries(recent-preview-tests PRIVATE moon-project-reader)
  add_test(NAME recent-preview COMMAND recent-preview-tests "${CMAKE_CURRENT_BINARY_DIR}/recent-preview-test-owned")
  add_executable(project-import-tests tests/project_import_test.cpp)
  target_link_libraries(project-import-tests PRIVATE moon-project-reader)
  add_test(NAME project-import COMMAND project-import-tests)
  add_executable(tilemap-project-tests tests/tilemap_project_test.cpp)
  target_link_libraries(tilemap-project-tests PRIVATE moon-project-reader)
  if(MSVC)
    target_link_options(tilemap-project-tests PRIVATE /STACK:8388608)
  endif()
  add_test(NAME tilemap-project COMMAND tilemap-project-tests)
  add_executable(free-tile-project-tests tests/free_tile_project_test.cpp)
  target_link_libraries(free-tile-project-tests PRIVATE moon-project-reader)
  if(MSVC)
    target_link_options(free-tile-project-tests PRIVATE /STACK:8388608)
  endif()
  add_test(NAME free-tile-project COMMAND free-tile-project-tests)
  add_executable(project-manifest-tests tests/project_manifest_test.cpp)
  add_executable(recovery-preferences-tests tests/recovery_preferences_test.cpp)
  add_executable(recovery-codec-tests tests/recovery_codec_test.cpp)
  target_link_libraries(recovery-codec-tests PRIVATE moon-recovery)
  add_test(NAME recovery-codec COMMAND recovery-codec-tests)
  add_test(NAME recovery-codec-parallel COMMAND recovery-codec-tests --parallel)
  add_test(NAME recovery-codec-sta-parallel COMMAND recovery-codec-tests --sta-parallel)
  set_tests_properties(recovery-codec-parallel recovery-codec-sta-parallel PROPERTIES TIMEOUT 30)
  target_link_libraries(recovery-preferences-tests PRIVATE moon-recovery)
  add_test(NAME recovery-preferences COMMAND recovery-preferences-tests)
  add_executable(recovery-catalog-tests tests/recovery_catalog_test.cpp)
  target_link_libraries(recovery-catalog-tests PRIVATE moon-recovery)
  add_test(NAME recovery-catalog COMMAND recovery-catalog-tests)
  add_executable(recovery-scheduler-tests tests/recovery_scheduler_test.cpp)
  target_link_libraries(recovery-scheduler-tests PRIVATE moon-recovery)
  add_test(NAME recovery-scheduler COMMAND recovery-scheduler-tests)
  add_executable(sprite-sheet-tests tests/sprite_sheet_test.cpp)
  add_executable(sprite-sheet-import-tests tests/sprite_sheet_import_test.cpp)
  add_executable(layer-merge-tests tests/layer_merge_test.cpp)
  target_link_libraries(layer-merge-tests PRIVATE moon-core)
  add_test(NAME layer-merge COMMAND layer-merge-tests)
  add_executable(gif-open-tests tests/gif_open_test.cpp)
  target_link_libraries(gif-open-tests PRIVATE moon-project-reader moon-gif-export moon-pattern-import)
  add_test(NAME gif-open COMMAND gif-open-tests "${CMAKE_CURRENT_BINARY_DIR}/gif-open-fixture.gif")
  target_link_libraries(sprite-sheet-import-tests PRIVATE moon-project-reader moon-pattern-import)
  add_test(NAME sprite-sheet-import COMMAND sprite-sheet-import-tests "${CMAKE_CURRENT_BINARY_DIR}/image-import-fixtures")
  target_link_libraries(sprite-sheet-tests PRIVATE moon-project-reader)
  add_test(NAME sprite-sheet COMMAND sprite-sheet-tests)
  add_executable(layer-export-tests tests/layer_export_test.cpp)
  target_link_libraries(layer-export-tests PRIVATE moon-project-reader zlibstatic)
  add_test(NAME layer-export COMMAND layer-export-tests)
  add_executable(export-protection-tests tests/export_protection_test.cpp)
  target_link_libraries(export-protection-tests PRIVATE moon-project-reader moon-gif-export)
  add_test(NAME export-protection COMMAND export-protection-tests)
  add_executable(palette-png-recent-paths-tests tests/palette_png_recent_paths_test.cpp)
  target_link_libraries(palette-png-recent-paths-tests PRIVATE moon-project-reader)
  add_test(NAME palette-png-recent-paths COMMAND palette-png-recent-paths-tests)
  add_executable(palette-columns-tests tests/palette_columns_test.cpp)
  target_link_libraries(palette-columns-tests PRIVATE moon-project-reader)
  add_test(NAME palette-columns COMMAND palette-columns-tests)
  add_executable(jpeg-frame-export-tests tests/jpeg_frame_export_test.cpp)
  target_link_libraries(jpeg-frame-export-tests PRIVATE moon-project-reader)
  add_test(NAME jpeg-frame-export COMMAND jpeg-frame-export-tests)
  add_executable(animation-layer-export-tests tests/animation_layer_export_test.cpp)
  target_link_libraries(animation-layer-export-tests PRIVATE moon-project-reader)
  add_test(NAME animation-layer-export COMMAND animation-layer-export-tests)
  add_executable(static-layer-export-tests tests/static_layer_export_test.cpp)
  target_link_libraries(static-layer-export-tests PRIVATE moon-project-reader)
  add_test(NAME static-layer-export COMMAND static-layer-export-tests)
  add_executable(palette-growth-tests tests/palette_growth_test.cpp)
  target_link_libraries(palette-growth-tests PRIVATE moon-core)
  add_test(NAME palette-growth COMMAND palette-growth-tests)
  add_executable(palette-layout-tests tests/palette_layout_test.cpp)
  target_link_libraries(palette-layout-tests PRIVATE moon-project-reader)
  add_test(NAME palette-layout COMMAND palette-layout-tests)
  add_executable(animation-selection-export-tests tests/animation_selection_export_test.cpp)
  target_link_libraries(animation-selection-export-tests PRIVATE moon-project-reader)
  add_test(NAME animation-selection-export COMMAND animation-selection-export-tests)
  add_executable(webp-export-tests tests/webp_export_test.cpp)
  target_include_directories(webp-export-tests PRIVATE "${PATTERN_SKIA_ROOT}")
  target_link_libraries(webp-export-tests PRIVATE moon-project-reader)
  add_test(NAME webp-export COMMAND webp-export-tests)
  add_executable(jpeg-export-tests tests/jpeg_export_test.cpp)
  target_link_libraries(jpeg-export-tests PRIVATE moon-project-reader moon-pattern-import)
  add_test(NAME jpeg-export COMMAND jpeg-export-tests)
  add_executable(image-export-tests tests/image_export_test.cpp)
  target_link_libraries(image-export-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(image-export-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME image-export COMMAND image-export-tests "${CMAKE_CURRENT_BINARY_DIR}/image-export-fixtures")
  add_executable(project-brush-roundtrip-tests tests/project_brush_roundtrip_test.cpp)
  target_link_libraries(project-brush-roundtrip-tests PRIVATE moon-project-reader)
  add_test(NAME project-brush-roundtrip COMMAND project-brush-roundtrip-tests)
  add_executable(document-pixel-format-tests tests/document_pixel_format_test.cpp)
  target_link_libraries(document-pixel-format-tests PRIVATE moon-project-reader moon-local-history)
  add_test(NAME document-pixel-format COMMAND document-pixel-format-tests)
  add_executable(palette-adobe-import-tests tests/palette_adobe_import_test.cpp)
  target_link_libraries(palette-adobe-import-tests PRIVATE moon-project-reader)
  add_test(NAME palette-adobe-import COMMAND palette-adobe-import-tests)
  add_executable(cel-thumbnail-pipeline-tests tests/cel_thumbnail_pipeline_test.cpp)
  target_link_libraries(cel-thumbnail-pipeline-tests PRIVATE moon-core)
  add_test(NAME cel-thumbnail-pipeline COMMAND cel-thumbnail-pipeline-tests)
  add_executable(palette-image-import-tests tests/palette_image_import_test.cpp)
  target_link_libraries(palette-image-import-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(palette-image-import-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME palette-image-import COMMAND palette-image-import-tests)
  add_executable(cel-thumbnail-tests tests/cel_thumbnail_test.cpp)
  target_link_libraries(cel-thumbnail-tests PRIVATE moon-core)
  add_test(NAME cel-thumbnail COMMAND cel-thumbnail-tests)
  add_executable(palette-import-tests tests/palette_import_test.cpp)
  target_link_libraries(palette-import-tests PRIVATE moon-project-reader)
  add_test(NAME palette-import COMMAND palette-import-tests)
  add_executable(tile-image-resize-tests tests/tile_image_resize_test.cpp)
  target_link_libraries(tile-image-resize-tests PRIVATE moon-project-reader)
  add_test(NAME tile-image-resize COMMAND tile-image-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/tile-image-owned")
  add_executable(palette-library-tests tests/palette_library_test.cpp)
  target_link_libraries(palette-library-tests PRIVATE moon-project-reader)
  add_test(NAME palette-library COMMAND palette-library-tests)
  add_executable(palette-clipboard-tests tests/palette_clipboard_test.cpp)
  target_link_libraries(palette-clipboard-tests PRIVATE moon-project-reader)
  add_test(NAME palette-clipboard COMMAND palette-clipboard-tests)
  add_executable(sheet-new-document-tests tests/sheet_new_document_test.cpp)
  target_link_libraries(sheet-new-document-tests PRIVATE moon-project-reader zlibstatic)
  add_test(NAME sheet-new-document COMMAND sheet-new-document-tests)
  add_executable(sheet-png-auto-tests tests/sheet_png_auto_test.cpp)
  target_link_libraries(sheet-png-auto-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(sheet-png-auto-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME sheet-png-auto COMMAND sheet-png-auto-tests)
  add_executable(svg-frame-export-tests tests/svg_frame_export_test.cpp)
  target_link_libraries(svg-frame-export-tests PRIVATE moon-project-reader)
  add_test(NAME svg-frame-export COMMAND svg-frame-export-tests)
  add_executable(ico-frame-export-tests tests/ico_frame_export_test.cpp)
  target_link_libraries(ico-frame-export-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(ico-frame-export-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME ico-frame-export COMMAND ico-frame-export-tests)
  add_executable(bmp-frame-export-tests tests/bmp_frame_export_test.cpp)
  target_link_libraries(bmp-frame-export-tests PRIVATE moon-project-reader)
  add_test(NAME bmp-frame-export COMMAND bmp-frame-export-tests)
  add_executable(svg-export-tests tests/svg_export_test.cpp)
  target_link_libraries(svg-export-tests PRIVATE moon-project-reader)
  add_test(NAME svg-export COMMAND svg-export-tests)
  add_executable(ico-export-tests tests/ico_export_test.cpp)
  target_link_libraries(ico-export-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(ico-export-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME ico-export COMMAND ico-export-tests)
  add_executable(bmp-export-tests tests/bmp_export_test.cpp)
  target_link_libraries(bmp-export-tests PRIVATE moon-project-reader)
  add_test(NAME bmp-export COMMAND bmp-export-tests)
  add_executable(png-auto-export-tests tests/png_auto_export_test.cpp)
  target_link_libraries(png-auto-export-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(png-auto-export-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME png-auto-export COMMAND png-auto-export-tests)
  add_executable(frame-png-export-tests tests/frame_png_export_test.cpp)
  target_link_libraries(frame-png-export-tests PRIVATE moon-project-reader zlibstatic)
  target_include_directories(frame-png-export-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME frame-png-export COMMAND frame-png-export-tests)
  add_executable(background-preset-tests tests/background_preset_test.cpp)
  target_link_libraries(background-preset-tests PRIVATE moon-project-reader zlibstatic)
  target_link_libraries(background-preset-tests PRIVATE moon-pattern-import)
  target_include_directories(background-preset-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  add_test(NAME background-preset COMMAND background-preset-tests)
  add_executable(canvas-trim-tests tests/canvas_trim_test.cpp)
  target_compile_definitions(canvas-trim-tests PRIVATE CANVAS_TRIM_PROJECT_ROUNDTRIP)
  target_link_libraries(canvas-trim-tests PRIVATE moon-project-reader)
  add_test(NAME canvas-trim COMMAND canvas-trim-tests)
  add_executable(canvas-crop-tests tests/canvas_crop_test.cpp)
  target_link_libraries(canvas-crop-tests PRIVATE moon-project-reader)
  add_test(NAME canvas-crop COMMAND canvas-crop-tests)
  add_executable(layer-panel-state-tests tests/layer_panel_state_test.cpp)
  target_link_libraries(layer-panel-state-tests PRIVATE moon-project-reader)
  add_executable(project-save-tests tests/project_save_test.cpp)
  target_link_libraries(project-save-tests PRIVATE moon-project-reader)
  add_test(NAME project-save COMMAND project-save-tests project-manifest-fixtures)
  add_test(NAME project-independent-open COMMAND project-save-tests --independent-open project-independent-open-owned)
  add_test(NAME project-save-raster-resources COMMAND project-save-tests --raster-resource-check)
  target_link_libraries(project-manifest-tests PRIVATE moon-project-reader moon-local-history)
  add_executable(project-reader-tests tests/project_reader_test.cpp)
  target_link_libraries(project-reader-tests PRIVATE moon-project-reader)
  find_program(MOON_NODE_EXECUTABLE node)
  if(MOON_NODE_EXECUTABLE)
    add_executable(optimized-rotation-tests tests/optimized_rotation_test.cpp)
    target_link_libraries(optimized-rotation-tests PRIVATE moon-core)
    add_test(NAME optimized-rotation-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-optimized-rotation-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/optimized-rotation-oracle.txt")
    set_tests_properties(optimized-rotation-oracle PROPERTIES FIXTURES_SETUP optimized-rotation)
    add_test(NAME optimized-rotation COMMAND optimized-rotation-tests "${CMAKE_CURRENT_BINARY_DIR}/optimized-rotation-oracle.txt")
    set_tests_properties(optimized-rotation PROPERTIES FIXTURES_REQUIRED optimized-rotation)
    add_executable(scaled-brush-tests tests/scaled_brush_test.cpp)
    target_link_libraries(scaled-brush-tests PRIVATE moon-core windowsapp)
    add_test(NAME scaled-brush-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-scaled-brush-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/scaled-brush-oracle.json")
    set_tests_properties(scaled-brush-oracle PROPERTIES FIXTURES_SETUP scaled-brush)
    add_test(NAME scaled-brush COMMAND scaled-brush-tests "${CMAKE_CURRENT_BINARY_DIR}/scaled-brush-oracle.json")
    set_tests_properties(scaled-brush PROPERTIES FIXTURES_REQUIRED scaled-brush)
    add_executable(indexed-animation-tests tests/indexed_animation_test.cpp)
    target_link_libraries(indexed-animation-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-animation-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-animation-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-animation-oracle.json")
    set_tests_properties(indexed-animation-oracle PROPERTIES FIXTURES_SETUP indexed-animation)
    add_test(NAME indexed-animation COMMAND indexed-animation-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-animation-oracle.json")
    set_tests_properties(indexed-animation PROPERTIES FIXTURES_REQUIRED indexed-animation)
    add_executable(indexed-adjustment-tests tests/indexed_adjustment_test.cpp)
    target_link_libraries(indexed-adjustment-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-adjustment-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-adjustment-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-adjustment-oracle.json")
    set_tests_properties(indexed-adjustment-oracle PROPERTIES FIXTURES_SETUP indexed-adjustment)
    add_test(NAME indexed-adjustment COMMAND indexed-adjustment-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-adjustment-oracle.json")
    set_tests_properties(indexed-adjustment PROPERTIES FIXTURES_REQUIRED indexed-adjustment)
    add_executable(indexed-canvas-tests tests/indexed_canvas_test.cpp)
    target_link_libraries(indexed-canvas-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-canvas-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-canvas-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-canvas-oracle.json")
    set_tests_properties(indexed-canvas-oracle PROPERTIES FIXTURES_SETUP indexed-canvas)
    add_test(NAME indexed-canvas COMMAND indexed-canvas-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-canvas-oracle.json")
    set_tests_properties(indexed-canvas PROPERTIES FIXTURES_REQUIRED indexed-canvas)
    add_executable(indexed-resize-tests tests/indexed_resize_test.cpp)
    target_link_libraries(indexed-resize-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-resize-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-resize-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-resize-oracle.json")
    set_tests_properties(indexed-resize-oracle PROPERTIES FIXTURES_SETUP indexed-resize)
    add_test(NAME indexed-resize COMMAND indexed-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-resize-oracle.json")
    set_tests_properties(indexed-resize PROPERTIES FIXTURES_REQUIRED indexed-resize)
    add_executable(indexed-outline-tests tests/indexed_outline_test.cpp)
    target_link_libraries(indexed-outline-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-outline-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-outline-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-outline-oracle.json")
    set_tests_properties(indexed-outline-oracle PROPERTIES FIXTURES_SETUP indexed-outline)
    add_test(NAME indexed-outline COMMAND indexed-outline-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-outline-oracle.json")
    set_tests_properties(indexed-outline PROPERTIES FIXTURES_REQUIRED indexed-outline)
    add_executable(indexed-antialias-tests tests/indexed_antialias_test.cpp)
    target_link_libraries(indexed-antialias-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-antialias-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-antialias-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-antialias-oracle.json")
    set_tests_properties(indexed-antialias-oracle PROPERTIES FIXTURES_SETUP indexed-antialias)
    add_test(NAME indexed-antialias COMMAND indexed-antialias-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-antialias-oracle.json")
    set_tests_properties(indexed-antialias PROPERTIES FIXTURES_REQUIRED indexed-antialias)
    add_executable(indexed-convolution-tests tests/indexed_convolution_test.cpp)
    target_link_libraries(indexed-convolution-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-convolution-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-convolution-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-convolution-oracle.json")
    set_tests_properties(indexed-convolution-oracle PROPERTIES FIXTURES_SETUP indexed-convolution)
    add_test(NAME indexed-convolution COMMAND indexed-convolution-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-convolution-oracle.json")
    set_tests_properties(indexed-convolution PROPERTIES FIXTURES_REQUIRED indexed-convolution)
    add_executable(indexed-filter-tests tests/indexed_filter_test.cpp)
    target_link_libraries(indexed-filter-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-filter-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-filter-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-filter-oracle.json")
    set_tests_properties(indexed-filter-oracle PROPERTIES FIXTURES_SETUP indexed-filter)
    add_test(NAME indexed-filter COMMAND indexed-filter-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-filter-oracle.json")
    set_tests_properties(indexed-filter PROPERTIES FIXTURES_REQUIRED indexed-filter)
    add_executable(indexed-replacement-tests tests/indexed_replacement_test.cpp)
    target_link_libraries(indexed-replacement-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-replacement-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-replacement-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-replacement-oracle.json")
    set_tests_properties(indexed-replacement-oracle PROPERTIES FIXTURES_SETUP indexed-replacement)
    add_test(NAME indexed-replacement COMMAND indexed-replacement-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-replacement-oracle.json")
    set_tests_properties(indexed-replacement PROPERTIES FIXTURES_REQUIRED indexed-replacement)
    add_executable(indexed-symmetry-tests tests/indexed_symmetry_test.cpp)
    target_link_libraries(indexed-symmetry-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-symmetry-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-symmetry-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-symmetry-oracle.json")
    set_tests_properties(indexed-symmetry-oracle PROPERTIES FIXTURES_SETUP indexed-symmetry)
    add_test(NAME indexed-symmetry COMMAND indexed-symmetry-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-symmetry-oracle.json")
    set_tests_properties(indexed-symmetry PROPERTIES FIXTURES_REQUIRED indexed-symmetry)
    add_executable(indexed-selection-tests tests/indexed_selection_test.cpp)
    target_link_libraries(indexed-selection-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-selection-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-selection-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-selection-oracle.json")
    set_tests_properties(indexed-selection-oracle PROPERTIES FIXTURES_SETUP indexed-selection)
    add_test(NAME indexed-selection COMMAND indexed-selection-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-selection-oracle.json")
    set_tests_properties(indexed-selection PROPERTIES FIXTURES_REQUIRED indexed-selection)
    add_executable(indexed-path-tests tests/indexed_path_test.cpp)
    target_link_libraries(indexed-path-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-path-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-path-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-path-oracle.json")
    set_tests_properties(indexed-path-oracle PROPERTIES FIXTURES_SETUP indexed-path)
    add_test(NAME indexed-path COMMAND indexed-path-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-path-oracle.json")
    set_tests_properties(indexed-path PROPERTIES FIXTURES_REQUIRED indexed-path)
    add_executable(indexed-shape-tests tests/indexed_shape_test.cpp)
    target_link_libraries(indexed-shape-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-shape-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-shape-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-shape-oracle.json")
    set_tests_properties(indexed-shape-oracle PROPERTIES FIXTURES_SETUP indexed-shape)
    add_test(NAME indexed-shape COMMAND indexed-shape-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-shape-oracle.json")
    set_tests_properties(indexed-shape PROPERTIES FIXTURES_REQUIRED indexed-shape)
    add_executable(indexed-gradient-tests tests/indexed_gradient_test.cpp)
    target_link_libraries(indexed-gradient-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-gradient-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-gradient-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-gradient-oracle.json")
    set_tests_properties(indexed-gradient-oracle PROPERTIES FIXTURES_SETUP indexed-gradient)
    add_test(NAME indexed-gradient COMMAND indexed-gradient-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-gradient-oracle.json")
    set_tests_properties(indexed-gradient PROPERTIES FIXTURES_REQUIRED indexed-gradient)
    add_executable(indexed-fill-tests tests/indexed_fill_test.cpp)
    target_link_libraries(indexed-fill-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-fill-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-fill-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-fill-oracle.json")
    set_tests_properties(indexed-fill-oracle PROPERTIES FIXTURES_SETUP indexed-fill)
    add_test(NAME indexed-fill COMMAND indexed-fill-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-fill-oracle.json")
    set_tests_properties(indexed-fill PROPERTIES FIXTURES_REQUIRED indexed-fill)
    add_executable(special-path-tests tests/special_path_test.cpp)
    target_link_libraries(special-path-tests PRIVATE moon-core windowsapp)
    add_test(NAME special-path-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-special-path-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/special-path-oracle.json")
    set_tests_properties(special-path-oracle PROPERTIES FIXTURES_SETUP special-path)
    add_test(NAME special-path COMMAND special-path-tests "${CMAKE_CURRENT_BINARY_DIR}/special-path-oracle.json")
    set_tests_properties(special-path PROPERTIES FIXTURES_REQUIRED special-path)
    add_executable(line-curve-path-tests tests/line_curve_path_test.cpp)
    target_link_libraries(line-curve-path-tests PRIVATE moon-core windowsapp)
    add_test(NAME line-curve-path-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-line-curve-path-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/line-curve-path-oracle.json")
    set_tests_properties(line-curve-path-oracle PROPERTIES FIXTURES_SETUP line-curve-path)
    add_test(NAME line-curve-path COMMAND line-curve-path-tests "${CMAKE_CURRENT_BINARY_DIR}/line-curve-path-oracle.json")
    set_tests_properties(line-curve-path PROPERTIES FIXTURES_REQUIRED line-curve-path)
    add_executable(basic-brush-rotation-tests tests/basic_brush_rotation_test.cpp)
    target_link_libraries(basic-brush-rotation-tests PRIVATE moon-core windowsapp)
    add_test(NAME basic-brush-rotation-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-basic-brush-rotation-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/basic-brush-rotation-oracle.json")
    set_tests_properties(basic-brush-rotation-oracle PROPERTIES FIXTURES_SETUP basic-brush-rotation)
    add_test(NAME basic-brush-rotation COMMAND basic-brush-rotation-tests "${CMAKE_CURRENT_BINARY_DIR}/basic-brush-rotation-oracle.json")
    set_tests_properties(basic-brush-rotation PROPERTIES FIXTURES_REQUIRED basic-brush-rotation)
    add_executable(brush-symmetry-tests tests/brush_symmetry_test.cpp)
    target_link_libraries(brush-symmetry-tests PRIVATE moon-core windowsapp)
    add_test(NAME brush-symmetry-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-brush-symmetry-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/brush-symmetry-oracle.json")
    set_tests_properties(brush-symmetry-oracle PROPERTIES FIXTURES_SETUP brush-symmetry)
    add_test(NAME brush-symmetry COMMAND brush-symmetry-tests "${CMAKE_CURRENT_BINARY_DIR}/brush-symmetry-oracle.json")
    set_tests_properties(brush-symmetry PROPERTIES FIXTURES_REQUIRED brush-symmetry)
    add_executable(universal-brush-tests tests/universal_brush_test.cpp)
    target_link_libraries(universal-brush-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME universal-brush COMMAND universal-brush-tests)
    add_executable(smooth-brush-tests tests/smooth_brush_test.cpp)
    target_link_libraries(smooth-brush-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME smooth-brush-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-smooth-brush-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/smooth-brush-oracle.json")
    set_tests_properties(smooth-brush-oracle PROPERTIES FIXTURES_SETUP smooth-brush)
    add_test(NAME smooth-brush COMMAND smooth-brush-tests "${CMAKE_CURRENT_BINARY_DIR}/smooth-brush-oracle.json")
    set_tests_properties(smooth-brush PROPERTIES FIXTURES_REQUIRED smooth-brush)
    add_executable(eyedropper-lens-tests tests/eyedropper_lens_test.cpp)
    add_executable(symmetry-hit-tests tests/symmetry_hit_test.cpp)
    target_include_directories(symmetry-hit-tests PRIVATE src)
    add_test(NAME symmetry-hit-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-symmetry-hit-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/symmetry-hit-oracle.txt")
    set_tests_properties(symmetry-hit-oracle PROPERTIES FIXTURES_SETUP symmetry-hit)
    add_test(NAME symmetry-hit COMMAND symmetry-hit-tests "${CMAKE_CURRENT_BINARY_DIR}/symmetry-hit-oracle.txt")
    set_tests_properties(symmetry-hit PROPERTIES FIXTURES_REQUIRED symmetry-hit)
    add_executable(eyedropper-quick-select-tests tests/eyedropper_quick_select_test.cpp)
    target_include_directories(eyedropper-quick-select-tests PRIVATE src)
    add_test(NAME eyedropper-quick-select-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-eyedropper-quick-select-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-quick-select-oracle.txt")
    set_tests_properties(eyedropper-quick-select-oracle PROPERTIES FIXTURES_SETUP eyedropper-quick-select)
    add_test(NAME eyedropper-quick-select COMMAND eyedropper-quick-select-tests "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-quick-select-oracle.txt")
    set_tests_properties(eyedropper-quick-select PROPERTIES FIXTURES_REQUIRED eyedropper-quick-select)
    target_link_libraries(eyedropper-lens-tests PRIVATE moon-skin windowsapp)
    add_test(NAME eyedropper-lens-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-eyedropper-lens-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-lens-oracle.json")
    set_tests_properties(eyedropper-lens-oracle PROPERTIES FIXTURES_SETUP eyedropper-lens)
    add_test(NAME eyedropper-lens COMMAND eyedropper-lens-tests "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-lens-oracle.json" "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    set_tests_properties(eyedropper-lens PROPERTIES FIXTURES_REQUIRED eyedropper-lens)
    add_executable(eyedropper-legacy-tests tests/eyedropper_legacy_test.cpp)
    target_link_libraries(eyedropper-legacy-tests PRIVATE moon-core windowsapp)
    add_test(NAME eyedropper-legacy-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-eyedropper-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-oracle.json")
    set_tests_properties(eyedropper-legacy-oracle PROPERTIES FIXTURES_SETUP eyedropper-legacy)
    add_test(NAME eyedropper-legacy COMMAND eyedropper-legacy-tests "${CMAKE_CURRENT_BINARY_DIR}/eyedropper-oracle.json")
    set_tests_properties(eyedropper-legacy PROPERTIES FIXTURES_REQUIRED eyedropper-legacy)
    add_executable(magic-eraser-tests tests/magic_eraser_test.cpp)
    target_link_libraries(magic-eraser-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME magic-eraser-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-magic-eraser-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/magic-eraser-oracle.json")
    set_tests_properties(magic-eraser-oracle PROPERTIES FIXTURES_SETUP magic-eraser)
    add_test(NAME magic-eraser COMMAND magic-eraser-tests "${CMAKE_CURRENT_BINARY_DIR}/magic-eraser-oracle.json")
    set_tests_properties(magic-eraser PROPERTIES FIXTURES_REQUIRED magic-eraser)
    add_executable(airbrush-tests tests/airbrush_test.cpp)
    target_link_libraries(airbrush-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME airbrush-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-airbrush-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/airbrush-oracle.json")
    set_tests_properties(airbrush-oracle PROPERTIES FIXTURES_SETUP airbrush)
    add_test(NAME airbrush COMMAND airbrush-tests "${CMAKE_CURRENT_BINARY_DIR}/airbrush-oracle.json")
    set_tests_properties(airbrush PROPERTIES FIXTURES_REQUIRED airbrush)
    add_executable(indexed-liquify-tests tests/indexed_liquify_test.cpp)
    target_link_libraries(indexed-liquify-tests PRIVATE moon-project-reader windowsapp)
    add_test(NAME indexed-liquify-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-liquify-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/liquify-oracle.json")
    set_tests_properties(indexed-liquify-oracle PROPERTIES FIXTURES_SETUP indexed-liquify)
    add_test(NAME indexed-liquify COMMAND indexed-liquify-tests "${CMAKE_CURRENT_BINARY_DIR}/liquify-oracle.json")
    set_tests_properties(indexed-liquify PROPERTIES FIXTURES_REQUIRED indexed-liquify)
    add_executable(indexed-brush-tests tests/indexed_brush_test.cpp)
    target_link_libraries(indexed-brush-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-brush-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-brush-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-brush-oracle.json")
    set_tests_properties(indexed-brush-oracle PROPERTIES FIXTURES_SETUP indexed-brush)
    add_test(NAME indexed-brush COMMAND indexed-brush-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-brush-oracle.json")
    set_tests_properties(indexed-brush PROPERTIES FIXTURES_REQUIRED indexed-brush)
    add_executable(indexed-history-tests tests/indexed_history_test.cpp)
    target_link_libraries(indexed-history-tests PRIVATE moon-core windowsapp)
    add_test(NAME indexed-history-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-history-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-history-oracle.json")
    set_tests_properties(indexed-history-oracle PROPERTIES FIXTURES_SETUP indexed-history)
    add_test(NAME indexed-history COMMAND indexed-history-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-history-oracle.json")
    set_tests_properties(indexed-history PROPERTIES FIXTURES_REQUIRED indexed-history)
    add_executable(indexed-raster-codec-tests tests/indexed_raster_codec_test.cpp)
    target_link_libraries(indexed-raster-codec-tests PRIVATE moon-project-reader moon-local-history)
    target_include_directories(indexed-raster-codec-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
    target_link_libraries(indexed-raster-codec-tests PRIVATE zlibstatic)
    add_test(NAME indexed-raster-codec-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-raster-codec-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-raster-codec-fixtures")
    set_tests_properties(indexed-raster-codec-oracle PROPERTIES FIXTURES_SETUP indexed-raster-codec)
    add_test(NAME indexed-raster-codec COMMAND indexed-raster-codec-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-raster-codec-fixtures")
    set_tests_properties(indexed-raster-codec PROPERTIES FIXTURES_REQUIRED indexed-raster-codec)
    add_executable(indexed-project-reader-tests tests/indexed_project_reader_test.cpp)
    target_link_libraries(indexed-project-reader-tests PRIVATE moon-project-reader)
    add_test(NAME indexed-project-reader-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-project-reader-fixtures.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-project-reader-fixtures")
    set_tests_properties(indexed-project-reader-oracle PROPERTIES FIXTURES_SETUP indexed-project-reader)
    add_test(NAME indexed-project-reader COMMAND indexed-project-reader-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-project-reader-fixtures")
    set_tests_properties(indexed-project-reader PROPERTIES FIXTURES_REQUIRED indexed-project-reader)
    add_test(NAME layer-panel-state-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-layer-panel-state-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/layer-panel-state-oracle.json")
    set_tests_properties(layer-panel-state-oracle PROPERTIES FIXTURES_SETUP layer-panel-state-oracle)
    add_test(NAME layer-panel-state COMMAND layer-panel-state-tests "${CMAKE_CURRENT_BINARY_DIR}/layer-panel-state-oracle.json")
    set_tests_properties(layer-panel-state PROPERTIES FIXTURES_REQUIRED layer-panel-state-oracle)
    set(MANIFEST_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/project-manifest-fixtures")
    add_custom_command(OUTPUT "${MANIFEST_FIXTURES}/valid.moonsprite"
      COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-project-manifest-fixtures.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${MANIFEST_FIXTURES}"
      DEPENDS scripts/make-project-manifest-fixtures.cjs "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/core/project-format-encode.ts" VERBATIM)
    add_custom_target(project-manifest-fixtures DEPENDS "${MANIFEST_FIXTURES}/valid.moonsprite")
    add_dependencies(project-manifest-tests project-manifest-fixtures)
    add_dependencies(project-save-tests project-manifest-fixtures)
    add_test(NAME project-manifest COMMAND project-manifest-tests project-manifest-fixtures)
    set(PROJECT_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/project-reader-fixtures")
    add_custom_command(OUTPUT "${PROJECT_FIXTURES}/legacy-0.zip" "${PROJECT_FIXTURES}/legacy-6.zip" "${PROJECT_FIXTURES}/edge.tiles" "${PROJECT_FIXTURES}/empty.tiles"
      COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-project-reader-fixtures.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_FIXTURES}"
      DEPENDS scripts/make-project-reader-fixtures.cjs "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/core/project-format-raster.ts"
      VERBATIM)
    add_custom_target(project-reader-fixtures DEPENDS "${PROJECT_FIXTURES}/legacy-0.zip" "${PROJECT_FIXTURES}/legacy-6.zip" "${PROJECT_FIXTURES}/edge.tiles" "${PROJECT_FIXTURES}/empty.tiles")
    add_dependencies(project-reader-tests project-reader-fixtures)
    add_test(NAME project-reader COMMAND project-reader-tests "${PROJECT_FIXTURES}")
    add_executable(image-orientation-tests tests/image_orientation_test.cpp)
    target_link_libraries(image-orientation-tests PRIVATE moon-project-reader moon-pattern-import windowsapp)
    target_include_directories(image-orientation-tests PRIVATE "${PATTERN_SKIA_ROOT}")
    set(IMAGE_ORIENTATION_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/image-orientation-owned")
    add_test(NAME image-orientation-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-image-orientation-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${IMAGE_ORIENTATION_FIXTURES}")
    set_tests_properties(image-orientation-oracle PROPERTIES FIXTURES_SETUP image-orientation TIMEOUT 60)
    add_test(NAME image-orientation COMMAND image-orientation-tests "${IMAGE_ORIENTATION_FIXTURES}")
    set_tests_properties(image-orientation PROPERTIES FIXTURES_REQUIRED image-orientation)
    set(PNG_EXIF_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/png-exif-owned")
    add_test(NAME png-exif-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-png-exif-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${PNG_EXIF_FIXTURES}")
    set_tests_properties(png-exif-oracle PROPERTIES FIXTURES_SETUP png-exif TIMEOUT 60)
    add_test(NAME png-exif COMMAND image-orientation-tests --png-exif "${PNG_EXIF_FIXTURES}")
    set_tests_properties(png-exif PROPERTIES FIXTURES_REQUIRED png-exif)
    set(RASTER_ALPHA_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/raster-alpha-owned")
    add_test(NAME raster-alpha-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-raster-alpha-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${RASTER_ALPHA_FIXTURES}" "$<TARGET_FILE:image-orientation-tests>")
    set_tests_properties(raster-alpha-oracle PROPERTIES FIXTURES_SETUP raster-alpha TIMEOUT 60)
    add_test(NAME raster-alpha COMMAND image-orientation-tests --raster-alpha "${RASTER_ALPHA_FIXTURES}")
    set_tests_properties(raster-alpha PROPERTIES FIXTURES_REQUIRED raster-alpha)
    set(PNG_STORAGE_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/png-storage-owned")
    add_test(NAME png-storage-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-png-storage-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${PNG_STORAGE_FIXTURES}")
    set_tests_properties(png-storage-oracle PROPERTIES FIXTURES_SETUP png-storage TIMEOUT 60)
    add_test(NAME png-storage COMMAND image-orientation-tests --png-storage "${PNG_STORAGE_FIXTURES}")
    set_tests_properties(png-storage PROPERTIES FIXTURES_REQUIRED png-storage)
    set(APNG_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/apng-owned")
    add_test(NAME apng-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-apng-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${APNG_FIXTURES}")
    set_tests_properties(apng-oracle PROPERTIES FIXTURES_SETUP apng TIMEOUT 60)
    add_test(NAME apng COMMAND image-orientation-tests --apng "${APNG_FIXTURES}")
    set_tests_properties(apng PROPERTIES FIXTURES_REQUIRED apng)
    set(ANIMATED_REFERENCE_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/animated-reference-owned")
    add_test(NAME animated-reference-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-animated-reference-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${ANIMATED_REFERENCE_FIXTURES}" "$<TARGET_FILE:image-orientation-tests>")
    set_tests_properties(animated-reference-oracle PROPERTIES FIXTURES_SETUP animated-reference TIMEOUT 60)
    add_test(NAME animated-reference COMMAND image-orientation-tests --animated-reference "${ANIMATED_REFERENCE_FIXTURES}")
    set_tests_properties(animated-reference PROPERTIES FIXTURES_REQUIRED animated-reference)
    set(GIF_BRUSH_FIXTURES "${CMAKE_CURRENT_BINARY_DIR}/gif-brush-owned")
    add_test(NAME gif-brush-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-gif-brush-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${GIF_BRUSH_FIXTURES}" "$<TARGET_FILE:image-orientation-tests>")
    set_tests_properties(gif-brush-oracle PROPERTIES FIXTURES_SETUP gif-brush TIMEOUT 60)
    add_test(NAME gif-brush COMMAND image-orientation-tests --gif-brush "${GIF_BRUSH_FIXTURES}")
    set_tests_properties(gif-brush PROPERTIES FIXTURES_REQUIRED gif-brush)
    add_test(NAME imported-image-names COMMAND image-orientation-tests --image-names "${CMAKE_CURRENT_BINARY_DIR}/imported-image-names-owned")

  endif()
  target_link_libraries(moon-pattern-import PRIVATE zlibstatic)
endif()

if(MOONSPRITE_BUILD_APP)
  set(ZLIB_LIBRARIES zlibstatic)
  set(ZLIB_INCLUDE_DIRS "${DEPS}/zlib;${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
  # Upstream's ICU custom command lacks VERBATIM (breaks paths containing &).
  # Materialize its output at configure time; our post-build command is quoted.
  set(SKIA_ICUDATA_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}")
  configure_file("${SKIA_DIR}/third_party/externals/icu/flutter/icudtl.dat" "${CMAKE_CURRENT_BINARY_DIR}/icudtl.dat" COPYONLY)
  add_subdirectory("${DEPS}/laf" deps/laf EXCLUDE_FROM_ALL)
  # Keep pinned dependency sources read-only. Compile an otherwise identical
  # MIT laf Windows backend with the UTF16 surrogate arithmetic corrected.
  # Bitwise OR with 0x10000 corrupts U+20000 and other supplementary scalars.
  file(READ "${DEPS}/laf/os/win/window.cpp" MOONSPRITE_LAF_WINDOW)
  set(MOONSPRITE_IME_OLD "unicode = (0x10000 | ((high_surrogate - 0xd800) << 10) | (wparam - 0xdc00));")
  set(MOONSPRITE_IME_NEW "unicode = (0x10000 + ((high_surrogate - 0xd800) << 10) + (wparam - 0xdc00));")
  string(FIND "${MOONSPRITE_LAF_WINDOW}" "${MOONSPRITE_IME_OLD}" MOONSPRITE_IME_OFFSET)
  if(MOONSPRITE_IME_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned laf IME implementation changed; re-audit the supplementary-character adapter.")
  endif()
  string(REPLACE "${MOONSPRITE_IME_OLD}" "${MOONSPRITE_IME_NEW}" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  # Preserve one IMM result as one native text edit instead of losing the
  # composition boundary in DefWindowProc's per-character WM_IME_CHAR output.
  string(REPLACE "#include \"os/win/ime_manager.h\"" "#include \"os/win/ime_manager.h\"\n#include \"native_ime_result.h\"" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  set(MOONSPRITE_IME_COMPOSITION_OLD "    case WM_IME_STARTCOMPOSITION: {")
  set(MOONSPRITE_IME_COMPOSITION_NEW [=[    case WM_IME_COMPOSITION: {
      if ((lparam & GCS_RESULTSTR) && moon::nativeImeResultSink) {
        auto context = ImmGetContext(m_hwnd);
        if (context) {
          const auto length = ImmGetCompositionStringW(context, GCS_RESULTSTR, nullptr, 0);
          std::wstring text;
          LONG copied = -1;
          if (length >= 0 && length % sizeof(wchar_t) == 0) {
            text.resize(length / sizeof(wchar_t));
            copied = ImmGetCompositionStringW(context, GCS_RESULTSTR, text.data(), length);
          }
          ImmReleaseContext(m_hwnd, context);
          if (copied == length && copied >= 0) {
            Event result;
            result.setType(Event::Callback);
            result.setCallback([hwnd=m_hwnd, text=moon::imeResultCodepoints(text)]() mutable {
              if (moon::nativeImeResultSink) moon::nativeImeResultSink(hwnd, std::move(text));
            });
            queueEvent(result);
            return 0; // Do not also synthesize WM_IME_CHAR for this result.
          }
        }
      }
      break; // Preserve the dependency's fallback when result acquisition fails.
    }
    case WM_IME_STARTCOMPOSITION: {]=])
  string(FIND "${MOONSPRITE_LAF_WINDOW}" "${MOONSPRITE_IME_COMPOSITION_OLD}" MOONSPRITE_IME_COMPOSITION_OFFSET)
  if(MOONSPRITE_IME_COMPOSITION_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned laf composition handling changed; re-audit native result batching.")
  endif()
  string(REPLACE "${MOONSPRITE_IME_COMPOSITION_OLD}" "${MOONSPRITE_IME_COMPOSITION_NEW}" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  target_include_directories(laf-os PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  # Pinned laf mixes unique_ptr deletion with IDropTarget's deleting Release.
  # Own one COM ref, revoke before dropping it, and detach before HWND teardown.
  string(REPLACE "\r\n" "\n" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  set(MOONSPRITE_DND_OLD [=[void WindowWin::onSetDragTarget()
{
  HRESULT result;
  // Drag target was set, then register for drag and drop.
  if (hasDragTarget()) {
    m_dragTargetAdapter = std::make_unique<DragTargetAdapter>(this);
    result = RegisterDragDrop(m_hwnd, reinterpret_cast<LPDROPTARGET>(m_dragTargetAdapter.get()));
    if (result != S_OK) {
      LOG(LogLevel::ERROR, "Could not register window for Drag & Drop: %d\n", result);
    }
  }
  else { // Drag target was unset (set to nullptr), then revoke DnD registration.
    m_dragTargetAdapter = nullptr;
    result = RevokeDragDrop(m_hwnd);
    if (result != S_OK) {
      LOG(LogLevel::ERROR, "Could not revoke Drag & Drop: %d\n", result);
    }
  }
}]=])
  set(MOONSPRITE_DND_NEW [=[void WindowWin::onSetDragTarget()
{
  // The window holds one COM reference independently of OLE registration.
  // Revoke may call Release(), so never delete the adapter before revoking.
  if (m_dragTargetAdapter) {
    auto* previous = m_dragTargetAdapter.release();
    const HRESULT result = RevokeDragDrop(m_hwnd);
    if (result != S_OK && result != DRAGDROP_E_NOTREGISTERED)
      LOG(LogLevel::ERROR, "Could not revoke Drag & Drop: %d\n", result);
    previous->Release();
  }
  if (hasDragTarget()) {
    m_dragTargetAdapter = std::make_unique<DragTargetAdapter>(this);
    m_dragTargetAdapter->AddRef();
    const HRESULT result = RegisterDragDrop(m_hwnd, m_dragTargetAdapter.get());
    if (result != S_OK) {
      LOG(LogLevel::ERROR, "Could not register window for Drag & Drop: %d\n", result);
      auto* failed = m_dragTargetAdapter.release();
      failed->Release();
    }
  }
}]=])
  string(FIND "${MOONSPRITE_LAF_WINDOW}" "${MOONSPRITE_DND_OLD}" MOONSPRITE_DND_OFFSET)
  if(MOONSPRITE_DND_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned laf drag-target ownership changed; re-audit the COM lifetime adapter.")
  endif()
  string(REPLACE "${MOONSPRITE_DND_OLD}" "${MOONSPRITE_DND_NEW}" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  set(MOONSPRITE_DND_DESTROY_OLD "WindowWin::~WindowWin()\n{\n  m_destroying = true;")
  set(MOONSPRITE_DND_DESTROY_NEW "WindowWin::~WindowWin()\n{\n  m_destroying = true;\n  if (m_dragTargetAdapter)\n    setDragTarget(nullptr);")
  string(FIND "${MOONSPRITE_LAF_WINDOW}" "${MOONSPRITE_DND_DESTROY_OLD}" MOONSPRITE_DND_DESTROY_OFFSET)
  if(MOONSPRITE_DND_DESTROY_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned laf HWND destruction changed; re-audit the COM lifetime adapter.")
  endif()
  string(REPLACE "${MOONSPRITE_DND_DESTROY_OLD}" "${MOONSPRITE_DND_DESTROY_NEW}" MOONSPRITE_LAF_WINDOW "${MOONSPRITE_LAF_WINDOW}")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_laf_window.cpp" CONTENT "${MOONSPRITE_LAF_WINDOW}" @ONLY)
  set_source_files_properties("${DEPS}/laf/os/win/window.cpp" TARGET_DIRECTORY laf-os PROPERTIES HEADER_FILE_ONLY TRUE)
  target_sources(laf-os PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_laf_window.cpp")
  # Keep the Windows presentation surface across activation on the same profile.
  set(MOON_SKIA_WINDOW_SOURCE "${DEPS}/laf/os/skia/skia_window_win.cpp")
  file(READ "${MOON_SKIA_WINDOW_SOURCE}" MOON_SKIA_WINDOW)
  string(REPLACE "\r\n" "\n" MOON_SKIA_WINDOW "${MOON_SKIA_WINDOW}")
  set(MOON_SKIA_PROFILE_OLD "  setColorSpace(WindowWin::colorSpace());")
  set(MOON_SKIA_PROFILE_NEW [=[
  const auto previous = colorSpace();
  const auto monitor = WindowWin::colorSpace();
  if (previous == monitor ||
      (previous && monitor &&
       SkColorSpace::Equals(static_cast<SkiaColorSpace*>(previous.get())->skColorSpace().get(),
                            static_cast<SkiaColorSpace*>(monitor.get())->skColorSpace().get())))
    return;
  setColorSpace(monitor);
]=])
  string(FIND "${MOON_SKIA_WINDOW}" "${MOON_SKIA_PROFILE_OLD}" MOON_SKIA_PROFILE_OFFSET)
  if(MOON_SKIA_PROFILE_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned laf monitor color-space callback changed.")
  endif()
  string(REPLACE "#include \"os/skia/skia_window_win.h\"" "#include \"os/skia/skia_window_win.h\"\n#include \"os/skia/skia_color_space.h\"" MOON_SKIA_WINDOW "${MOON_SKIA_WINDOW}")
  string(REPLACE "${MOON_SKIA_PROFILE_OLD}" "${MOON_SKIA_PROFILE_NEW}" MOON_SKIA_WINDOW "${MOON_SKIA_WINDOW}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_skia_window_win.cpp" CONTENT "${MOON_SKIA_WINDOW}" @ONLY)
  set_source_files_properties("${MOON_SKIA_WINDOW_SOURCE}" TARGET_DIRECTORY laf-os PROPERTIES HEADER_FILE_ONLY TRUE)
  target_sources(laf-os PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_skia_window_win.cpp")
  add_subdirectory("${DEPS}/aseprite/src/observable" deps/observable EXCLUDE_FROM_ALL)
  add_subdirectory("${DEPS}/aseprite/third_party/fmt" deps/fmt EXCLUDE_FROM_ALL)
  include_directories("${DEPS}/aseprite/src" "${DEPS}/aseprite/src/observable")
  add_subdirectory("${DEPS}/aseprite/src/ui" deps/ui EXCLUDE_FROM_ALL)
  # Reuse the MIT menu state machine with the user-requested shorter hover delay.
  # Generate the adaptation in build/ so dependency sources remain pristine.
  set(MOON_MENU_SOURCE "${DEPS}/aseprite/src/ui/menu.cpp")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MOON_MENU_SOURCE}")
  file(READ "${MOON_MENU_SOURCE}" MOON_MENU_CODE)
  if(NOT MOON_MENU_CODE MATCHES "static const int kTimeoutToOpenSubmenu = 250;")
    message(FATAL_ERROR "Upstream menu hover contract changed; review the native delay adaptation")
  endif()
  string(REPLACE "static const int kTimeoutToOpenSubmenu = 250;" "static const int kTimeoutToOpenSubmenu = 80;" MOON_MENU_CODE "${MOON_MENU_CODE}")
  # Composite menu alpha against parent pixels in PixelMenu, avoiding layered-window corner artifacts.
  string(REPLACE "MenuBoxWindow::MenuBoxWindow(MenuItem* menuitem) : Window(WithoutTitleBar, \"\"), m_menuitem(menuitem)\n{" "MenuBoxWindow::MenuBoxWindow(MenuItem* menuitem) : Window(WithoutTitleBar, \"\"), m_menuitem(menuitem)\n{\n  setTransparent(false);" MOON_MENU_CODE "${MOON_MENU_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/menu-hover.cpp" CONTENT "${MOON_MENU_CODE}" @ONLY)
  # Programmatic value changes clear input history, while identical live
  # refreshes preserve it as in the legacy browser. User transactions
  # retain the existing property through an explicit scoped property marker.
  set(MOON_ENTRY_SOURCE "${DEPS}/aseprite/src/ui/entry.cpp")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MOON_ENTRY_SOURCE}")
  file(READ "${MOON_ENTRY_SOURCE}" MOON_ENTRY_CODE)
  string(REPLACE "\r\n" "\n" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  set(MOON_ENTRY_OLD "void Entry::onSetText()\n{\n  Widget::onSetText();")
  string(FIND "${MOON_ENTRY_CODE}" "${MOON_ENTRY_OLD}" MOON_ENTRY_OFFSET)
  if(MOON_ENTRY_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned Entry text setter changed; review local history reset adaptation")
  endif()
  file(RELATIVE_PATH MOON_ENTRY_HISTORY_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/entry_edit_history.h")
  string(REPLACE "#include \"ui/entry.h\"" "#include \"ui/entry.h\"\n#include \"${MOON_ENTRY_HISTORY_HEADER}\"" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  string(REPLACE "${MOON_ENTRY_OLD}" "${MOON_ENTRY_OLD}\n  if (!hasProperty(\"moonsprite.input-edit-history-active\")) {\n    auto history = std::dynamic_pointer_cast<moon::EntryEditHistory>(getProperty(moon::EntryEditHistory::propertyName));\n    if (history) history->sync(*this);\n  }" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  # Entry's original mouse scan mixes scaled glyph positions with unscaled
  # scroll offsets/widths. Keep its selection and edge-scroll algorithm, but
  # convert every horizontal operand into the same physical coordinate space.
  foreach(MOON_ENTRY_MOUSE_CONTRACT IN ITEMS
      "int scrollX = m_boxes[scroll].x;"
      "x + m_boxes[i].width)"
      "scrollX = m_boxes[scroll].x;")
    string(FIND "${MOON_ENTRY_CODE}" "${MOON_ENTRY_MOUSE_CONTRACT}" MOON_ENTRY_MOUSE_OFFSET)
    if(MOON_ENTRY_MOUSE_OFFSET LESS 0)
      message(FATAL_ERROR "Pinned Entry mouse geometry changed; review scale adaptation")
    endif()
  endforeach()
  string(REPLACE "int scrollX = m_boxes[scroll].x;" "float scrollX = m_boxes[scroll].x * m_scale.x;" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  string(REPLACE "x + m_boxes[i].width)" "x + m_boxes[i].width * m_scale.x)" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  string(REPLACE "scrollX = m_boxes[scroll].x;" "scrollX = m_boxes[scroll].x * m_scale.x;" MOON_ENTRY_CODE "${MOON_ENTRY_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_entry.cpp" CONTENT "${MOON_ENTRY_CODE}" @ONLY)
  # Legacy NativeTooltipBridge owns a global enabled gate,600ms title delay
  # and delayed focus hints. Patch only the pinned MIT source generated copy.
  set(MOON_TOOLTIP_SOURCE "${DEPS}/aseprite/src/ui/tooltips.cpp")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MOON_TOOLTIP_SOURCE}")
  file(READ "${MOON_TOOLTIP_SOURCE}" MOON_TOOLTIP_CODE)
  string(REPLACE "\r\n" "\n" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  foreach(MOON_TOOLTIP_CONTRACT IN ITEMS
      "static const int kDefaultTooltipDelayMsecs = 300;"
      "TooltipManager::TooltipManager() : m_delay(kDefaultTooltipDelayMsecs)\n{"
      "TooltipManager::~TooltipManager()\n{"
      "bool TooltipManager::onProcessMessage(Message* msg)\n{"
      "void TooltipManager::onTick()\n{")
    string(FIND "${MOON_TOOLTIP_CODE}" "${MOON_TOOLTIP_CONTRACT}" MOON_TOOLTIP_OFFSET)
    if(MOON_TOOLTIP_OFFSET LESS 0)
      message(FATAL_ERROR "Pinned TooltipManager changed; re-audit the global preference adapter")
    endif()
  endforeach()
  file(RELATIVE_PATH MOON_TOOLTIP_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/native_tooltip_policy.h")
  string(REPLACE "#include \"ui/tooltips.h\"" "#include \"ui/tooltips.h\"\n#include \"${MOON_TOOLTIP_HEADER}\"" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "static const int kDefaultTooltipDelayMsecs = 300;" "static const int kDefaultTooltipDelayMsecs = 600;" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "TooltipManager::TooltipManager() : m_delay(kDefaultTooltipDelayMsecs)\n{" "TooltipManager::TooltipManager() : m_delay(kDefaultTooltipDelayMsecs)\n{\n  m_target.widget=nullptr; moon::tooltips::policy().cancel[this] = [this] { if(m_timer)m_timer->stop(); if(m_tipWindow){m_tipWindow->closeWindow(nullptr);m_tipWindow.reset();} m_target.widget=nullptr; };" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "TooltipManager::~TooltipManager()\n{" "TooltipManager::~TooltipManager()\n{\n  moon::tooltips::policy().cancel.erase(this);" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "manager->addMessageFilter(kMouseEnterMessage, this);" "manager->addMessageFilter(kMouseEnterMessage, this);\n  manager->addMessageFilter(kFocusEnterMessage, this);\n  manager->addMessageFilter(kFocusLeaveMessage, this);" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "bool TooltipManager::onProcessMessage(Message* msg)\n{" "bool TooltipManager::onProcessMessage(Message* msg)\n{\n  if(!moon::tooltips::enabled())return false;" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "case kMouseEnterMessage: {" "case kFocusEnterMessage:\n    case kMouseEnterMessage: {" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "case kMouseLeaveMessage:" "case kFocusLeaveMessage:\n    case kMouseLeaveMessage:" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "void TooltipManager::onTick()\n{" "void TooltipManager::onTick()\n{\n  if(!moon::tooltips::enabled()){if(m_timer)m_timer->stop();return;}" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  # Re-evaluate painted visible text at display time, preserving complete hints
  # for clipped labels and excluding icon artwork from text equivalence.
  string(REPLACE "  if (!m_tipWindow) {\n    m_tipWindow = std::make_unique<TipWindow>(m_target.tipInfo.text);"
    "  if(m_target.widget && moon::tooltips::policy().redundant && moon::tooltips::policy().redundant(m_target.widget,m_target.tipInfo.text)){moon::tooltips::policy().cancel.at(this)();return;}\n  if (!m_tipWindow) {\n    m_tipWindow = std::make_unique<TipWindow>(m_target.tipInfo.text);"
    MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  # Match the legacy title surface: bounded text, no arrow, below/above
  # anchor with5px gap and8px viewport margin, using physical native units.
  string(REPLACE "new TextBox(\"\", LEFT | TOP)" "new TextBox(\"\", LEFT | TOP | WORDWRAP)" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "  makeFixed();\n  initTheme();" "  makeFixed();\n  initTheme();\n  m_textBox->setTransparent(false);\n  setBorder(gfx::Border(4*guiscale(),3*guiscale(),4*guiscale(),4*guiscale()));\n  m_textBox->setBounds(gfx::Rect(0,0,280*guiscale(),10*guiscale()));" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  string(REPLACE "    if (!arrowAlign)\n      target.setOrigin(m_target.widget->mousePosInDisplay() + 12 * guiscale());" "    if (!arrowAlign)arrowAlign=TOP;" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  set(MOON_TOOLTIP_POINT_BEGIN "bool TipWindow::pointAt(int arrowAlign, const gfx::Rect& target, const ui::Display* display)\n{")
  string(FIND "${MOON_TOOLTIP_CODE}" "${MOON_TOOLTIP_POINT_BEGIN}" MOON_TOOLTIP_POINT_OFFSET)
  if(MOON_TOOLTIP_POINT_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned tooltip placement changed; re-audit native anchor placement")
  endif()
  string(FIND "${MOON_TOOLTIP_CODE}" "void TipWindow::adjustTargetFrom" MOON_TOOLTIP_POINT_END)
  if(MOON_TOOLTIP_POINT_END LESS MOON_TOOLTIP_POINT_OFFSET)
    message(FATAL_ERROR "Pinned tooltip placement end changed; review adapter")
  endif()
  string(SUBSTRING "${MOON_TOOLTIP_CODE}" 0 ${MOON_TOOLTIP_POINT_OFFSET} MOON_TOOLTIP_PREFIX)
  string(SUBSTRING "${MOON_TOOLTIP_CODE}" ${MOON_TOOLTIP_POINT_END} -1 MOON_TOOLTIP_SUFFIX)
  set(MOON_TOOLTIP_CODE "${MOON_TOOLTIP_PREFIX}${MOON_TOOLTIP_POINT_BEGIN}\n  m_target=target;m_arrowAlign=0;const auto viewport=display->bounds();const int margin=8*guiscale(),gap=5*guiscale();m_textBox->setBounds(gfx::Rect(0,0,std::max(1,std::min(280*guiscale(),viewport.w-2*margin-border().width())),10*guiscale()));remapWindow();const auto measured=moon::tooltips::policy().measure?moon::tooltips::policy().measure(text(),std::max(1,std::min(280*guiscale(),viewport.w-2*margin-border().width()))):std::pair<int,int>{bounds().w-border().width(),bounds().h-border().height()};const int width=measured.first+border().width(),height=measured.second+border().height();const int left=std::max(viewport.x+margin,std::min(viewport.x2()-width-margin,target.x));const int top=target.y2()+height+6*guiscale()<=viewport.y2()?target.y2()+gap:std::max(viewport.y+margin,target.y-height-gap);ui::fit_bounds(display,this,gfx::Rect(left,top,width,height));return true;\n}\n\n${MOON_TOOLTIP_SUFFIX}")
  string(REPLACE "void TooltipManager::removeTooltipFor(Widget* widget)\n{" "void TooltipManager::removeTooltipFor(Widget* widget)\n{\n  if(m_target.widget==widget)moon::tooltips::policy().cancel.at(this)();" MOON_TOOLTIP_CODE "${MOON_TOOLTIP_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_tooltips.cpp" CONTENT "${MOON_TOOLTIP_CODE}" @ONLY)
  # MIT UI Display compositor: keep pinned dependency sources read-only.
  set(MOON_DISPLAY_SOURCE "${DEPS}/aseprite/src/ui/display.cpp")
  file(READ "${MOON_DISPLAY_SOURCE}" MOON_DISPLAY_CODE)
  set(MOON_DISPLAY_LOOP "  for (const UILayerRef& layer : m_layers) {")
  set(MOON_DISPLAY_FLIP "void Display::flipDisplay()\n{")
  foreach(anchor IN ITEMS "${MOON_DISPLAY_FLIP}" "${MOON_DISPLAY_LOOP}" "\n#if DEBUG_DIRTY_RECTS")
    string(FIND "${MOON_DISPLAY_CODE}" "${anchor}" MOON_DISPLAY_OFFSET)
    if(MOON_DISPLAY_OFFSET LESS 0)
      message(FATAL_ERROR "Pinned Display compositor changed; review app luminance adapter")
    endif()
  endforeach()
  file(RELATIVE_PATH MOON_DISPLAY_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/native_app_luminance.h")
  file(RELATIVE_PATH MOON_MOTION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/native_ui_motion_layers.h")
  file(RELATIVE_PATH MOON_SHADE_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/modal_shade.h")
  string(REPLACE "#include \"ui/display.h\"" "#include \"ui/display.h\"\n#include \"${MOON_DISPLAY_HEADER}\"\n#include \"${MOON_MOTION_HEADER}\"\n#include \"${MOON_SHADE_HEADER}\"" MOON_DISPLAY_CODE "${MOON_DISPLAY_CODE}")
  string(REPLACE "${MOON_DISPLAY_FLIP}" "${MOON_DISPLAY_FLIP}\n  moon::ModalShade::syncDisplay(this);" MOON_DISPLAY_CODE "${MOON_DISPLAY_CODE}")
  string(REPLACE "${MOON_DISPLAY_LOOP}" "  moon::ui_motion::composeBeforeFlip(*this);\n  {\n  moon::app_luminance::Composition appLuminance(windowSurface.get(), m_dirtyRegion);\n${MOON_DISPLAY_LOOP}\n    if(moon::ui_motion::nestedInDisplay(*this, layer))continue;" MOON_DISPLAY_CODE "${MOON_DISPLAY_CODE}")
  string(REPLACE "\n#if DEBUG_DIRTY_RECTS" "\n  } // Restore completed UI group through the app presentation filter.\n  moon::app_luminance::observe(windowSurface.get());\n#if DEBUG_DIRTY_RECTS" MOON_DISPLAY_CODE "${MOON_DISPLAY_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_display.cpp" CONTENT "${MOON_DISPLAY_CODE}" @ONLY)
  # MIT UI group entrances use existing UILayers; retain dependency files.
  file(RELATIVE_PATH MOON_MOTION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/native_ui_motion_layers.h")
  file(READ "${DEPS}/aseprite/src/ui/widget.cpp" MOON_MOTION_WIDGET_CODE)
  set(MOON_MOTION_SURFACE "  os::SurfaceRef dstSurface = display->backLayer()->surface();")
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_MOTION_SURFACE}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI Widget paint surface changed; review UI motion adapter")
  endif()
  string(REPLACE "#include \"ui/widget.h\"" "#include \"ui/widget.h\"\n#include \"${MOON_MOTION_HEADER}\"" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "${MOON_MOTION_SURFACE}" "  os::SurfaceRef dstSurface = moon::ui_motion::EntranceLayer::paintSurface(*this, display->backLayer()->surface());" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Clip before transparent parent replay, which otherwise traverses every
  # sibling even when the native host already completely occludes this widget.
  string(REPLACE "bool Widget::paintEvent(Graphics* graphics, const bool isBg)\n{" "bool Widget::paintEvent(Graphics* graphics, const bool isBg)\n{\n  if (moon::ui_motion::parentPainted(*this)) return true;\n  moon::ui_motion::ScopedHostPaintClip hostPaintClip(*this, *graphics);\n  if (graphics->getClipBounds().isEmpty()) return true;" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # MIT Widget::paint visits descendants in breadth-first order. Reject only
  # this widget's paint outside the damage, after enqueuing its children: a
  # decorative descendant may legitimately extend beyond its parent's bounds.
  set(MOON_REPLAY_REGION "    // Intersect drawRegion with widget's drawable region.")
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_REPLAY_REGION}" MOON_REPLAY_OFFSET)
  if(MOON_REPLAY_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned Widget replay traversal changed; review damage culling")
  endif()
  string(REPLACE "${MOON_REPLAY_REGION}" "    static const bool fullReplay = std::getenv(\"MOONSPRITE_UI_REPLAY_REFERENCE\") != nullptr;\n    if (!fullReplay && widget->type() != kWindowWidget &&\n        (moon::ui_motion::parentPainted(*widget) || !widget->bounds().intersects(drawRegion.bounds())))\n      continue;\n\n${MOON_REPLAY_REGION}" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Intersect before subtracting hundreds of children, not after constructing
  # the complete perforated parent region for a tiny button repaint. The scope
  # affects only this getDrawableRegion call; invalidation/hit regions stay whole.
  string(REPLACE "namespace ui {" "namespace ui {\nnamespace {\nthread_local const gfx::Region* moonReplayDamage = nullptr;\nstruct MoonReplayDamageScope {\n  const gfx::Region* previous;\n  explicit MoonReplayDamageScope(const gfx::Region* damage):previous(moonReplayDamage){moonReplayDamage=damage;}\n  ~MoonReplayDamageScope(){moonReplayDamage=previous;}\n};\n}" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  set(MOON_REPLAY_QUERY "    widget->getDrawableRegion(region, kCutTopWindows);")
  set(MOON_REPLAY_MASK "  getRegion(region);\n\n  // Cut the top windows areas")
  foreach(anchor IN ITEMS "${MOON_REPLAY_QUERY}" "${MOON_REPLAY_MASK}")
    string(FIND "${MOON_MOTION_WIDGET_CODE}" "${anchor}" MOON_REPLAY_OFFSET)
    if(MOON_REPLAY_OFFSET LESS 0)
      message(FATAL_ERROR "Pinned Widget region query changed; review bounded replay")
    endif()
  endforeach()
  string(REPLACE "${MOON_REPLAY_QUERY}" "    { MoonReplayDamageScope damage(fullReplay ? nullptr : &drawRegion);\n      widget->getDrawableRegion(region, kCutTopWindows); }" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "${MOON_REPLAY_MASK}" "  getRegion(region);\n  if (moonReplayDamage) region &= *moonReplayDamage;\n  if (region.isEmpty()) return;\n\n  // Cut the top windows areas" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  file(RELATIVE_PATH MOON_REPLAY_PROFILE_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_CURRENT_SOURCE_DIR}/src/native_repaint_profile.h")
  string(REPLACE "#include \"ui/widget.h\"" "#include \"ui/widget.h\"\n#include \"${MOON_REPLAY_PROFILE_HEADER}\"" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "void Widget::getDrawableRegion(gfx::Region& region, DrawableRegionFlags flags)\n{" "void Widget::getDrawableRegion(gfx::Region& region, DrawableRegionFlags flags)\n{\n  moon::NativeRepaintScope repaintScope(0);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "void Widget::paint(Graphics* graphics, const gfx::Region& drawRegion, const bool isBg)\n{" "void Widget::paint(Graphics* graphics, const gfx::Region& drawRegion, const bool isBg)\n{\n  moon::NativeRepaintScope repaintScope(1);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "bool Widget::paintEvent(Graphics* graphics, const bool isBg)\n{" "bool Widget::paintEvent(Graphics* graphics, const bool isBg)\n{\n  moon::NativeRepaintScope repaintScope(2);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "void Widget::onInvalidateRegion(const Region& region)\n{" "void Widget::onInvalidateRegion(const Region& region)\n{\n  if (moon::ScopedGeometryDamage::covers(bounds()) && moon::ScopedGeometryDamage::covers(region.bounds())) return;\n  moon::NativeRepaintScope repaintScope(3);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "GraphicsPtr Widget::getGraphics(const gfx::Rect& clip)\n{" "GraphicsPtr Widget::getGraphics(const gfx::Rect& clip)\n{\n  moon::NativeRepaintScope repaintScope(4);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # A live geometry frame repaints once, after its child bounds have settled.
  set(MOON_RESIZE_INVALIDATE [=[  // TODO Test moving this inside the if (m_bounds != rc) { ... }
  // block, so the widget is invalidted only when the bounds are
  // really changed.
  invalidate();]=])
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_RESIZE_INVALIDATE}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI bounds invalidation changed; review geometry damage scope")
  endif()
  string(REPLACE "${MOON_RESIZE_INVALIDATE}" "  if (!moon::ScopedGeometryDamage::covers(rc)) invalidate();" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Invalidating a widget only retains the drawable portion of its accumulated
  # update region; calculating anything beyond that union cannot change it.
  set(MOON_INVALIDATE_REGION "    getDrawableRegion(reg2, kCutTopWindows);\n    m_updateRegion.createIntersection(reg1, reg2);")
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_INVALIDATE_REGION}" MOON_REPLAY_OFFSET)
  if(MOON_REPLAY_OFFSET LESS 0)
    message(FATAL_ERROR "Pinned Widget invalidation region changed")
  endif()
  string(REPLACE "${MOON_INVALIDATE_REGION}" "    static const bool fullReplay = std::getenv(\"MOONSPRITE_UI_REPLAY_REFERENCE\") != nullptr;\n    MoonReplayDamageScope damage(fullReplay ? nullptr : &reg1);\n${MOON_INVALIDATE_REGION}" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Draw requests already carry a bounded damage region. Restrict the final
  # visibility walk before calculating child and window occlusion.
  set(MOON_FLUSH_REGION [=[        widget->getDrawableRegion(drawable, kCutTopWindows);
        widget->m_updateRegion &= drawable;]=])
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_FLUSH_REGION}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI redraw region changed")
  endif()
  string(REPLACE "${MOON_FLUSH_REGION}" [=[        static const bool fullReplay = std::getenv("MOONSPRITE_UI_REPLAY_REFERENCE") != nullptr;
        MoonReplayDamageScope damage(fullReplay ? nullptr : &widget->m_updateRegion);
        widget->getDrawableRegion(drawable, kCutTopWindows);
        widget->m_updateRegion &= drawable;]=] MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # An opaque skin pixel needs no transparent-window background replay.
  set(MOON_PARENT_REPLAY "      parentWidget->paint(graphics, rgn, true);")
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_PARENT_REPLAY}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI parent replay changed")
  endif()
  string(REPLACE "${MOON_PARENT_REPLAY}" [=[      static const bool fullUnderlay = std::getenv("MOONSPRITE_DIALOG_UNDERLAY_REFERENCE") != nullptr;
      if (!fullUnderlay && type() == kWindowWidget && !moon::ui_motion::paintsToGroup(*this)) {
        if (auto mask = std::dynamic_pointer_cast<moon::WindowUnderlay>(getProperty(moon::WindowUnderlay::key)))
          rgn = mask->damage(bounds(), rgn);
      }
      if (auto underlay = std::dynamic_pointer_cast<moon::ControlUnderlay>(getProperty(moon::ControlUnderlay::key));
          underlay && underlay->paint(*graphics))
        rgn = gfx::Region();
      if (!fullUnderlay && !rgn.isEmpty() && type() != kWindowWidget &&
          moon::ui_motion::paintControlBackdrop(*this, *graphics))
        rgn = gfx::Region();
      if (!rgn.isEmpty())
        parentWidget->paint(graphics, rgn, true);]=] MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Existing drawable-region/transparent-parent replay must not treat a
  # transient group target as opaque pixels in the original back layer.
  set(MOON_MOTION_REPLAY "                       base::AddRef(graphics->getInternalSurface()),")
  set(MOON_MOTION_CHILD "    for (auto child : children()) {\n      if (child->isVisible()) {\n        Region reg3;")
  set(MOON_MOTION_WINDOW "        if (!(*it)->isVisible())\n          continue;")
  set(MOON_MOTION_CLEAR "    enableFlags(HIDDEN);\n\n    Widget* parentWidget = nullptr;")
  foreach(anchor IN ITEMS "${MOON_MOTION_REPLAY}" "${MOON_MOTION_CHILD}" "${MOON_MOTION_WINDOW}" "${MOON_MOTION_CLEAR}")
    string(FIND "${MOON_MOTION_WIDGET_CODE}" "${anchor}" MOON_MOTION_ANCHOR)
    if(MOON_MOTION_ANCHOR LESS 0)
      message(FATAL_ERROR "Pinned UI paint replay/occlusion changed; review group adapter")
    endif()
  endforeach()
  string(REPLACE "${MOON_MOTION_CLEAR}" "    moon::ui_motion::prepareGroupReplay(*this, *graphics);\n${MOON_MOTION_CLEAR}" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "${MOON_MOTION_REPLAY}" "                       moon::ui_motion::replayPaintSurface(*widget, base::AddRef(graphics->getInternalSurface()))," MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "${MOON_MOTION_CHILD}" "    for (auto child : children()) {\n      if (child->isVisible() && !moon::ui_motion::parentPainted(*child) && !child->hasProperty(moon::ControlUnderlay::key) && !moon::ui_motion::paintsToGroup(*child) &&\n          (!moonReplayDamage || child->type() == kWindowWidget || child->bounds().intersects(moonReplayDamage->bounds()))) {\n        Region reg3;" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # The editor draws its common back layer once, before its child paint queue.
  # Cutting hundreds of child holes fragments one resize into hundreds of
  # repeated canvas/timeline/chrome paints. Retain that shared back layer and
  # explicitly deliver the same damage to children below.
  string(REPLACE "if (!(flags & kUseChildArea) && !children().empty()) {" "if (!(flags & kUseChildArea) && !children().empty() && !hasProperty(\"moonsprite.retain-child-underlay\")) {" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  string(REPLACE "${MOON_MOTION_WINDOW}" "        if (!(*it)->isVisible() || moon::ui_motion::paintsToGroup(*(*it)))\n          continue;" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  # Retaining group underlay means the parent update region now includes
  # child pixels. Preserve invalidation delivery to those separate UI targets.
  set(MOON_MOTION_INVALIDATE "  for (auto child : m_children)\n    child->invalidateRegion(reg1);")
  string(FIND "${MOON_MOTION_WIDGET_CODE}" "${MOON_MOTION_INVALIDATE}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI child invalidation changed; review group targets")
  endif()
  # Parent-painted controls forward their own changes to the host. Once the
  # host is invalidating, visiting them again would recurse into that host.
  string(REPLACE "${MOON_MOTION_INVALIDATE}" "  for (auto child : m_children)\n    if (!moon::ui_motion::parentPainted(*child))\n      child->invalidateRegion(hasProperty(\"moonsprite.retain-child-underlay\") || child->hasProperty(moon::ControlUnderlay::key) || moon::ui_motion::paintsToGroup(*child) ? region : reg1);" MOON_MOTION_WIDGET_CODE "${MOON_MOTION_WIDGET_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_widget.cpp" CONTENT "${MOON_MOTION_WIDGET_CODE}" @ONLY)
  file(READ "${DEPS}/aseprite/src/ui/window.cpp" MOON_MOTION_WINDOW_CODE)
  foreach(anchor IN ITEMS "    Manager::getDefault()->_openWindow(this, m_isAutoRemap);" "  m_closer = closer;" "Window::~Window()\n{")
    string(FIND "${MOON_MOTION_WINDOW_CODE}" "${anchor}" MOON_MOTION_ANCHOR)
    if(MOON_MOTION_ANCHOR LESS 0)
      message(FATAL_ERROR "Pinned UI Window lifecycle changed; review UI motion adapter")
    endif()
  endforeach()
  string(REPLACE "#include \"ui/window.h\"" "#include \"ui/window.h\"\n#include \"${MOON_MOTION_HEADER}\"" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  string(REPLACE "    Manager::getDefault()->_openWindow(this, m_isAutoRemap);" "    Manager::getDefault()->_openWindow(this, m_isAutoRemap);\n    moon::ui_motion::EntranceLayer::opened(*this);" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  string(REPLACE "  m_closer = closer;" "  moon::ui_motion::EntranceLayer::closed(*this);\n  m_closer = closer;" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  string(REPLACE "Window::~Window()\n{" "Window::~Window()\n{\n  moon::ui_motion::EntranceLayer::closed(*this);" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  # Extension dialogs use Aseprite foreground hit/focus/keyboard semantics,
  # but their async runtime must return from open before it can pump responses.
  set(MOON_ASYNC_MODAL_ANCHOR "  Manager::getDefault()->_runModalWindow(this);")
  string(FIND "${MOON_MOTION_WINDOW_CODE}" "${MOON_ASYNC_MODAL_ANCHOR}" MOON_ASYNC_MODAL_AT)
  if(MOON_ASYNC_MODAL_AT LESS 0)
    message(FATAL_ERROR "Pinned UI foreground modal loop changed; review async dialog adapter")
  endif()
  string(REPLACE "${MOON_ASYNC_MODAL_ANCHOR}" "  if (hasProperty(moon::ui_motion::asyncModalKey)) return;\n${MOON_ASYNC_MODAL_ANCHOR}" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  string(REPLACE "  onClose(ev);" "  onClose(ev);\n  if (hasProperty(moon::ui_motion::asyncModalKey)) m_isForeground = false;" MOON_MOTION_WINDOW_CODE "${MOON_MOTION_WINDOW_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_window.cpp" CONTENT "${MOON_MOTION_WINDOW_CODE}" @ONLY)
  # View scrolling normally copies the back layer. While that layer is an
  # entrance underlay, keep the existing full repaint fallback for this region.
  file(READ "${DEPS}/aseprite/src/ui/view.cpp" MOON_MOTION_VIEW_CODE)
  set(MOON_MOTION_SCROLL "  if (display && !display->nativeWindow()->gpuAcceleration()) {")
  string(FIND "${MOON_MOTION_VIEW_CODE}" "${MOON_MOTION_SCROLL}" MOON_MOTION_ANCHOR)
  if(MOON_MOTION_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI View scrolling changed; review group underlay adapter")
  endif()
  string(REPLACE "#include \"ui/view.h\"" "#include \"ui/view.h\"\n#include \"${MOON_MOTION_HEADER}\"" MOON_MOTION_VIEW_CODE "${MOON_MOTION_VIEW_CODE}")
  string(REPLACE "${MOON_MOTION_SCROLL}" "  if (display && !display->nativeWindow()->gpuAcceleration() && !moon::ui_motion::requiresLiveRepaint(display, cpos)) {" MOON_MOTION_VIEW_CODE "${MOON_MOTION_VIEW_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_view.cpp" CONTENT "${MOON_MOTION_VIEW_CODE}" @ONLY)
  file(READ "${DEPS}/aseprite/src/ui/button.cpp" MOON_BUTTON_CODE)
  set(MOON_BUTTON_FOCUS [=[          if (isSelected())
            setSelected(false);]=])
  string(FIND "${MOON_BUTTON_CODE}" "${MOON_BUTTON_FOCUS}" MOON_BUTTON_ANCHOR)
  if(MOON_BUTTON_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI button focus handling changed")
  endif()
  string(REPLACE "${MOON_BUTTON_FOCUS}" [=[          if (isSelected() && !hasCapture())
            setSelected(false);]=] MOON_BUTTON_CODE "${MOON_BUTTON_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_button.cpp" CONTENT "${MOON_BUTTON_CODE}" @ONLY)
  file(READ "${DEPS}/aseprite/src/ui/manager.cpp" MOON_MANAGER_CODE)
  # Native pointer events resolve against the display and capture at dispatch,
  # after preceding events have had a chance to change the widget tree.
  set(MOON_NATIVE_BUTTON_HANDLERS [=[
namespace {
class NativePointerMessage final : public MouseMessage {
public:
  using MouseMessage::MouseMessage;
};
}

void Manager::handleMouseMove(Display* display,
                              const gfx::Point& mousePos,
                              const KeyModifiers modifiers,
                              const PointerType pointerType,
                              const float pressure)
{
  auto* message = new NativePointerMessage(kMouseMoveMessage, pointerType, m_mouseButton,
                                            modifiers, mousePos, gfx::Point(), false, pressure);
  message->setDisplay(display);
  enqueueMessage(message);
}

void Manager::handleMouseDown(Display* display,
                              const gfx::Point& mousePos,
                              MouseButton mouseButton,
                              KeyModifiers modifiers,
                              PointerType pointerType,
                              const float pressure)
{
  auto* message = new NativePointerMessage(kMouseDownMessage, pointerType, mouseButton,
                                           modifiers, mousePos, gfx::Point(), false, pressure);
  message->setDisplay(display);
  enqueueMessage(message);
}

void Manager::handleMouseUp(Display* display,
                            const gfx::Point& mousePos,
                            MouseButton mouseButton,
                            KeyModifiers modifiers,
                            PointerType pointerType)
{
  auto* message = new NativePointerMessage(kMouseUpMessage, pointerType, mouseButton,
                                           modifiers, mousePos);
  message->setDisplay(display);
  enqueueMessage(message);
}

void Manager::handleMouseDoubleClick(Display* display,
                                     const gfx::Point& mousePos,
                                     MouseButton mouseButton,
                                     KeyModifiers modifiers,
                                     PointerType pointerType,
                                     const float pressure)
{
  auto* message = new NativePointerMessage(kDoubleClickMessage, pointerType, mouseButton,
                                           modifiers, mousePos, gfx::Point(), false, pressure);
  message->setDisplay(display);
  enqueueMessage(message);
}

]=])
  string(FIND "${MOON_MANAGER_CODE}" "void Manager::handleMouseMove(" MOON_BUTTON_START)
  string(FIND "${MOON_MANAGER_CODE}" "void Manager::handleMouseWheel(" MOON_BUTTON_END)
  if(MOON_BUTTON_START LESS 0 OR MOON_BUTTON_END LESS_EQUAL MOON_BUTTON_START)
    message(FATAL_ERROR "Pinned UI manager button handlers changed")
  endif()
  math(EXPR MOON_BUTTON_LENGTH "${MOON_BUTTON_END}-${MOON_BUTTON_START}")
  string(SUBSTRING "${MOON_MANAGER_CODE}" ${MOON_BUTTON_START} ${MOON_BUTTON_LENGTH} MOON_OLD_BUTTON_HANDLERS)
  string(REPLACE "${MOON_OLD_BUTTON_HANDLERS}" "${MOON_NATIVE_BUTTON_HANDLERS}" MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  set(MOON_BEFORE_FILTERS "    bool done = false;

    // Send this message to filters")
  string(FIND "${MOON_MANAGER_CODE}" "${MOON_BEFORE_FILTERS}" MOON_MANAGER_ANCHOR)
  if(MOON_MANAGER_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI manager dispatch changed")
  endif()
  string(REPLACE "${MOON_BEFORE_FILTERS}" [=[
    bool done = false;
    bool geometryRelease = false;
    if (auto* pointer = dynamic_cast<NativePointerMessage*>(msg)) {
      // Input queued for a retired display has already been detached.
      if (!pointer->display()) {
        done = true;
      }
      else {
        const bool geometryCapture = capture_widget &&
          capture_widget->getProperty("moonsprite.geometry-capture");
        geometryRelease = geometryCapture && pointer->type() == kMouseUpMessage;
        if (!capture_widget || (pointer->type() == kMouseMoveMessage && !geometryCapture))
          updateMouseWidgets(pointer->position(), pointer->display());
        if (pointer->type() == kMouseDownMessage && !handleWindowZOrder()) {
          done = true;
        }
        else {
          if (auto* recipient = capture_widget ? capture_widget : mouse_widget)
            pointer->setRecipient(recipient);
          if (pointer->type() == kMouseDownMessage && !onEnqueueMouseDown(pointer))
            done = true;
        }
      }
    }

    // Send this message to filters]=] MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  string(REPLACE "      if (!msg_filter.empty()) {" "      if (!done && !msg_filter.empty()) {" MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  string(REPLACE "    // Remove the message from the used_msg_queue" [=[
    if (geometryRelease && !capture_widget && msg->display()) {
      auto* pointer = static_cast<MouseMessage*>(msg);
      updateMouseWidgets(pointer->position(), pointer->display());
      generateSetCursorMessage(pointer->display(), pointer->position(),
                               pointer->modifiers(), pointer->pointerType());
    }

    // Remove the message from the used_msg_queue]=] MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  # A captured geometry drag only needs the last point of a consecutive
  # motion burst. Preserve buttons, key events and other gesture samples.
  set(MOON_NATIVE_PICK [=[        const bool geometryCapture = capture_widget &&
          capture_widget->getProperty("moonsprite.geometry-capture");]=])
  string(FIND "${MOON_MANAGER_CODE}" "${MOON_NATIVE_PICK}" MOON_MANAGER_ANCHOR)
  if(MOON_MANAGER_ANCHOR LESS 0)
    message(FATAL_ERROR "Native pointer geometry handling changed")
  endif()
  string(REPLACE "${MOON_NATIVE_PICK}" [=[        const bool geometryCapture = capture_widget &&
          capture_widget->getProperty("moonsprite.geometry-capture");
        if (geometryCapture && pointer->type() == kMouseMoveMessage) {
          while (!msg_queue.empty()) {
            auto* next = dynamic_cast<NativePointerMessage*>(msg_queue.front());
            if (!next || next->type() != kMouseMoveMessage ||
                next->display() != pointer->display() ||
                next->pointerType() != pointer->pointerType() ||
                next->modifiers() != pointer->modifiers() ||
                next->button() != pointer->button())
              break;
            msg_queue.pop_front();
            delete pointer;
            pointer = next;
            msg = next;
            *eraseIt = next;
          }
          pointer->display()->updateLastMousePos(pointer->position());
        }]=] MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  # Removing a widget recipient during layout only mutates the messages.
  # Avoid allocating and copying two std::lists for every changed control.
  set(MOON_REMOVE_TYPED [=[  removeQueuedMessageIf([widget, type](Message* msg) {
    if (msg->type() == type)
      msg->removeRecipient(widget);
    return false;
  });]=])
  string(FIND "${MOON_MANAGER_CODE}" "${MOON_REMOVE_TYPED}" MOON_MANAGER_ANCHOR)
  if(MOON_MANAGER_ANCHOR LESS 0)
    message(FATAL_ERROR "Pinned UI manager typed message removal changed")
  endif()
  string(REPLACE "${MOON_REMOVE_TYPED}" [=[  ASSERT(manager_thread == std::this_thread::get_id());
  for (const auto* queue : { &msg_queue, &used_msg_queue })
    for (auto* msg : *queue)
      if (msg->type() == type)
        msg->removeRecipient(widget);]=] MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  string(REPLACE "    capture_widget->disableFlags(HAS_CAPTURE);" [=[
    capture_widget->removeProperty("moonsprite.geometry-capture");
    capture_widget->disableFlags(HAS_CAPTURE);]=] MOON_MANAGER_CODE "${MOON_MANAGER_CODE}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_manager.cpp" CONTENT "${MOON_MANAGER_CODE}" @ONLY)
  get_target_property(MOON_UI_SOURCES ui-lib SOURCES)
  list(REMOVE_ITEM MOON_UI_SOURCES menu.cpp entry.cpp tooltips.cpp display.cpp widget.cpp window.cpp view.cpp manager.cpp button.cpp)
  set_property(TARGET ui-lib PROPERTY SOURCES ${MOON_UI_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/menu-hover.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_entry.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_tooltips.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_display.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_widget.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_window.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_view.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_manager.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/moonsprite_button.cpp")
  enable_language(RC)
  add_executable(moonsprite-native WIN32 src/main.cpp src/editor_shared_colors.cpp src/editor_extension_workspace.cpp src/extension_storage.cpp src/editor_canvas.cpp src/editor_dialogs.cpp src/editor_sheet_import.cpp src/editor_reference.cpp src/editor_folder_browser.cpp src/editor_canvas_references.cpp src/canvas_reference_dialog.cpp src/editor_history.cpp src/editor_tablet.cpp src/editor_help.cpp src/editor_project_information.cpp src/project_information_format.cpp src/editor_release_notes.cpp src/editor_recent_projects.cpp src/editor_gallery.cpp src/editor_home_sections.cpp src/editor_home_banner.cpp src/editor_home_recovery.cpp src/editor_diagnostics.cpp src/runtime_diagnostics.cpp src/editor_rotation.cpp src/editor_isometric.cpp src/editor_slices.cpp src/editor_background.cpp src/editor_project_rollback.cpp src/editor_text.cpp
  src/extension_menu_adapter.cpp src/extension_panel_host.cpp src/extension_settings_dialog.cpp src/extension_preferences.cpp src/extension_install_dialog.cpp src/editor_layer_move.cpp src/editor_shortcuts.cpp src/editor_shortcut_inputs.cpp src/editor_key_display.cpp src/editor_device_tools.cpp src/editor_brush_rotation.cpp src/editor_touch.cpp src/editor_theme.cpp src/editor_usage.cpp src/editor_frame_capture.cpp src/editor_input.cpp src/editor_lifecycle.cpp src/editor_palette.cpp src/editor_panels.cpp src/editor_refresh.cpp src/editor_recovery.cpp src/editor_session.cpp src/editor_native_save.cpp src/editor_pending_gradient_io.cpp src/editor_smoke.cpp src/editor_timeline.cpp src/editor_tools.cpp src/timeline_button.cpp src/native_tooltip_check.cpp src/canvas_renderer.cpp src/canvas_adaptive_contrast.cpp src/legacy_cursors.cpp src/pixel_font.cpp src/pixel_text_area.cpp src/native_widgets.cpp src/native_color_picker.cpp)
  target_sources(moonsprite-native PRIVATE src/moonsprite.rc)
  target_link_libraries(moonsprite-native PRIVATE moon-brush-preferences moon-usage-statistics moon-gif-export moon-core moon-pattern-import moon-skin moon-project-reader ui-lib clip comdlg32 comctl32 shell32 winmm advapi32)
  target_include_directories(moonsprite-native PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_compile_definitions(moonsprite-native PRIVATE NOMINMAX)
  set_property(SOURCE src/main.cpp src/editor_canvas.cpp src/editor_dialogs.cpp src/editor_reference.cpp src/editor_history.cpp src/editor_tablet.cpp src/editor_help.cpp src/editor_project_information.cpp src/editor_release_notes.cpp src/editor_recent_projects.cpp src/editor_gallery.cpp src/editor_home_sections.cpp src/editor_home_banner.cpp src/editor_home_recovery.cpp src/editor_diagnostics.cpp src/runtime_diagnostics.cpp src/extension_form_image.cpp src/editor_rotation.cpp src/editor_isometric.cpp src/editor_slices.cpp src/editor_background.cpp src/editor_project_rollback.cpp src/editor_text.cpp
  src/editor_layer_move.cpp src/editor_shortcuts.cpp src/editor_shortcut_inputs.cpp src/editor_key_display.cpp src/editor_device_tools.cpp src/editor_brush_rotation.cpp src/editor_touch.cpp src/editor_usage.cpp src/editor_frame_capture.cpp src/editor_input.cpp src/editor_lifecycle.cpp src/editor_palette.cpp src/editor_panels.cpp src/editor_refresh.cpp src/editor_recovery.cpp src/editor_session.cpp src/editor_smoke.cpp src/editor_timeline.cpp src/editor_tools.cpp APPEND PROPERTY COMPILE_OPTIONS /bigobj)
  target_link_options(moonsprite-native PRIVATE /ENTRY:wWinMainCRTStartup)
  # Keep an address map matching the sole Release binary for crash/perf diagnosis.
  target_link_options(moonsprite-native PRIVATE "$<$<CONFIG:Release>:/MAP>")
  add_executable(canvas-performance-tests tests/canvas_performance_test.cpp src/canvas_renderer.cpp)
  target_link_libraries(canvas-performance-tests PRIVATE moon-core ui-lib)
  target_include_directories(canvas-performance-tests PRIVATE src)
  target_compile_definitions(canvas-performance-tests PRIVATE NOMINMAX)
  add_executable(key-display-tests tests/key_display_test.cpp)
  target_include_directories(key-display-tests PRIVATE src)
  add_test(NAME key-display COMMAND key-display-tests)
  add_executable(painting-cursor-tests tests/painting_cursor_test.cpp)
  target_include_directories(painting-cursor-tests PRIVATE src)
  target_link_libraries(painting-cursor-tests PRIVATE laf-gfx)
  if(MOON_NODE_EXECUTABLE)
    add_test(NAME painting-cursor-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-painting-cursor-oracle.cjs")
    set_tests_properties(painting-cursor-oracle PROPERTIES FIXTURES_SETUP painting-cursor-data RUN_SERIAL TRUE TIMEOUT 60)
    add_test(NAME painting-cursor COMMAND painting-cursor-tests "${CMAKE_CURRENT_BINARY_DIR}/painting-cursor-oracle.txt")
    set_tests_properties(painting-cursor PROPERTIES FIXTURES_REQUIRED painting-cursor-data TIMEOUT 30)
  endif()
  add_executable(canvas-adaptive-contrast-tests tests/canvas_adaptive_contrast_test.cpp src/canvas_adaptive_contrast.cpp)
  add_executable(ui-font-fallback-tests tests/ui_font_fallback_test.cpp src/pixel_font.cpp)
  target_link_libraries(ui-font-fallback-tests PRIVATE ui-lib)
  target_include_directories(ui-font-fallback-tests PRIVATE src)
  target_compile_definitions(ui-font-fallback-tests PRIVATE NOMINMAX)
  add_test(NAME ui-font-fallback COMMAND ui-font-fallback-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts" "${CMAKE_CURRENT_BINARY_DIR}/ui-font-fallback-owned")
  target_link_libraries(canvas-adaptive-contrast-tests PRIVATE ui-lib windowsapp)
  target_include_directories(canvas-adaptive-contrast-tests PRIVATE src)
  target_compile_definitions(canvas-adaptive-contrast-tests PRIVATE NOMINMAX)
  if(MOON_NODE_EXECUTABLE)
    add_test(NAME canvas-adaptive-contrast-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-canvas-adaptive-contrast-oracle.cjs")
    set_tests_properties(canvas-adaptive-contrast-oracle PROPERTIES FIXTURES_SETUP canvas-adaptive-contrast-data RUN_SERIAL TRUE TIMEOUT 60)
    add_test(NAME canvas-adaptive-contrast COMMAND canvas-adaptive-contrast-tests "${CMAKE_CURRENT_BINARY_DIR}/canvas-adaptive-contrast-oracle.txt")
    set_tests_properties(canvas-adaptive-contrast PROPERTIES FIXTURES_REQUIRED canvas-adaptive-contrast-data TIMEOUT 60)
  endif()
  add_test(NAME canvas-performance COMMAND canvas-performance-tests)
  add_test(NAME canvas-checkerboard COMMAND canvas-performance-tests --checkerboard)
  add_test(NAME canvas-tilemap-preview COMMAND canvas-performance-tests --tilemap-preview)
  add_test(NAME extension-workspace-ui COMMAND moonsprite-native --extension-workspace-check)
  add_test(NAME extension-preferences-ui COMMAND moonsprite-native --extension-preferences-check)
  set_tests_properties(extension-preferences-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME extension-menus-ui COMMAND moonsprite-native --extension-menus-check)
  set_tests_properties(extension-menus-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME extension-settings-ui COMMAND moonsprite-native --extension-settings-check)
  set_tests_properties(extension-settings-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME extension-install-ui COMMAND moonsprite-native --extension-install-check)
  set_tests_properties(extension-install-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(extension-workspace-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME extension-form-ui COMMAND moonsprite-native --extension-form-check)
  set_tests_properties(extension-form-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME shared-dialog-geometry-ui COMMAND moonsprite-native --dialog-geometry-check)
  add_test(NAME folder-browser-ui COMMAND moonsprite-native --folder-browser-check)
  set_tests_properties(shared-dialog-geometry-ui folder-browser-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
  add_test(NAME checkerboard-preferences COMMAND moonsprite-native --checkerboard-preferences-check)
  add_test(NAME preferences-catalog COMMAND moonsprite-native --preferences-catalog-check)
  add_test(NAME performance-ui COMMAND moonsprite-native --performance-ui-check)
  add_test(NAME brush-preview COMMAND moonsprite-native --brush-preview-check)
  add_test(NAME brush-preview-performance COMMAND moonsprite-native --brush-preview-performance-check)
  add_test(NAME wheel-performance COMMAND moonsprite-native --wheel-performance-check)
  add_test(NAME modifier-brush-performance COMMAND moonsprite-native --modifier-brush-performance-check)
  add_test(NAME drawing-pan-performance COMMAND moonsprite-native --drawing-pan-performance-check)
  add_test(NAME hit-testing-performance COMMAND moonsprite-native --hit-testing-performance-check)
  set_tests_properties(hit-testing-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 90 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(drawing-pan-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 90 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(modifier-brush-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 90 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME large-timeline-performance COMMAND moonsprite-native --large-timeline-performance-check)
  add_test(NAME layer-content-icons COMMAND moonsprite-native --layer-content-icons-check)
  set_tests_properties(layer-content-icons PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(large-timeline-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 90 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(wheel-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(brush-preview brush-preview-performance PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(performance-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 40)
  add_test(NAME skin-resize-render COMMAND moonsprite-native --skin-resize-check)
  add_test(NAME layers-render COMMAND moonsprite-native --layers-check)
  add_test(NAME plain-number-entry COMMAND moonsprite-native --plain-number-check)
  add_test(NAME color-editor-popup COMMAND moonsprite-native --color-editor-check)
  set_tests_properties(color-editor-popup PROPERTIES RUN_SERIAL TRUE TIMEOUT 30)
  add_test(NAME document-panes-ui COMMAND moonsprite-native --multi-document-check --document-panes-only)
  set_tests_properties(document-panes-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 40 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME multi-document COMMAND moonsprite-native --multi-document-check)
  set_tests_properties(multi-document PROPERTIES RUN_SERIAL TRUE TIMEOUT 40 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME new-document-dialog COMMAND moonsprite-native --new-document-check)
  set_tests_properties(new-document-dialog PROPERTIES RUN_SERIAL TRUE TIMEOUT 30 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME checkbox-component COMMAND moonsprite-native --checkbox-check)
  add_test(NAME switch-component COMMAND moonsprite-native --switch-check)
  add_test(NAME layer-context-menu COMMAND moonsprite-native --layer-context-check)
  add_test(NAME workspace-layout COMMAND moonsprite-native --workspace-check)
  add_test(NAME panel-docking-interactions COMMAND moonsprite-native --docking-check)
  add_test(NAME palette-mouse-startup COMMAND moonsprite-native --palette-mouse-check)
  add_test(NAME selection-interactions COMMAND moonsprite-native --selection-check)
  add_test(NAME focus-resume COMMAND moonsprite-native --focus-resume-check)
  add_test(NAME deselect-transform COMMAND moonsprite-native --deselect-check)
  add_test(NAME home-workspace COMMAND moonsprite-native --home-check)
  add_test(NAME window-input-hit-testing COMMAND moonsprite-native --window-input-check)
  set_tests_properties(window-input-hit-testing PROPERTIES RUN_SERIAL TRUE TIMEOUT 40)
  find_program(MOON_POWERSHELL NAMES pwsh powershell REQUIRED)
  add_custom_command(TARGET moonsprite-native POST_BUILD
    # A checkout can inherit a Low integrity label from a development sandbox.
    # A Low-labelled executable starts at Low even from Explorer and cannot save
    # normal user preferences/documents. Deliver the desktop app at Medium;
    # this does not elevate it or change any user-data directory permissions.
    COMMAND "${MOON_POWERSHELL}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/ensure-native-app-integrity.ps1" -ExecutablePath "$<TARGET_FILE:moonsprite-native>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:moonsprite-native>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/moonsprite-app.ico" "$<TARGET_FILE_DIR:moonsprite-native>/moonsprite-app.ico"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/moonsprite-file.ico" "$<TARGET_FILE_DIR:moonsprite-native>/moonsprite-file.ico"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:moonsprite-native>/assets/home"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/示例.moonsprite" "$<TARGET_FILE_DIR:moonsprite-native>/assets/home/示例.moonsprite"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SKIA_DIR}/third_party/externals/icu/flutter/icudtl.dat" "$<TARGET_FILE_DIR:moonsprite-native>/icudtl.dat"
    VERBATIM)
  add_custom_command(TARGET moonsprite-native POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:moonsprite-native>/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/assets/licenses/ag-psd-LICENSE.txt" "$<TARGET_FILE_DIR:moonsprite-native>/licenses/ag-psd-LICENSE.txt"
    VERBATIM)
  foreach(item IN ITEMS "leveldb-1.23/LICENSE" "snappy-1.2.2/COPYING" "aseprite/src/ui/LICENSE.txt" "laf/LICENSE.txt" "aseprite/src/observable/LICENSE.txt" "aseprite/third_party/fmt/LICENSE" "laf/clip/LICENSE.txt" "skia-m124/LICENSE" "skia-m124/third_party/externals/libwebp/COPYING" "skia-m124/third_party/externals/libwebp/PATENTS" "libvpx-1.15.2/LICENSE" "libvpx-1.15.2/PATENTS" "libvpx-1.15.2/third_party/libwebm/LICENSE.TXT" "libvpx-1.15.2/third_party/libwebm/PATENTS.TXT")
    string(REPLACE "/" "-" notice "${item}")
    add_custom_command(TARGET moonsprite-native POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:moonsprite-native>/licenses"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${DEPS}/${item}" "$<TARGET_FILE_DIR:moonsprite-native>/licenses/${notice}"
      VERBATIM)
  endforeach()
endif()

add_executable(color-picker-tests tests/color_picker_test.cpp)
target_include_directories(color-picker-tests PRIVATE src)
add_test(NAME color-picker COMMAND color-picker-tests)

add_executable(global-color-sampling-tests tests/global_color_sampling_test.cpp)
target_include_directories(global-color-sampling-tests PRIVATE src)
add_test(NAME global-color-sampling COMMAND global-color-sampling-tests)
add_executable(canvas-color-sampling-tests tests/canvas_color_sampling_test.cpp)
target_include_directories(canvas-color-sampling-tests PRIVATE src)
add_test(NAME canvas-color-sampling COMMAND canvas-color-sampling-tests)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME canvas-color-sampling-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-canvas-color-sampling-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/canvas-color-sampling-oracle.txt")
  set_tests_properties(canvas-color-sampling-oracle PROPERTIES FIXTURES_SETUP canvas-color-sampling-oracle)
  add_test(NAME canvas-color-sampling-contract COMMAND canvas-color-sampling-tests "${CMAKE_CURRENT_BINARY_DIR}/canvas-color-sampling-oracle.txt")
  set_tests_properties(canvas-color-sampling-contract PROPERTIES FIXTURES_REQUIRED canvas-color-sampling-oracle)
endif()
if(MOON_NODE_EXECUTABLE)
  add_test(NAME global-color-sampling-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-global-color-sampling-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/global-color-sampling-oracle.txt")
  set_tests_properties(global-color-sampling-oracle PROPERTIES FIXTURES_SETUP global-color-sampling-oracle)
  add_test(NAME global-color-sampling-contract COMMAND global-color-sampling-tests "${CMAKE_CURRENT_BINARY_DIR}/global-color-sampling-oracle.txt")
  set_tests_properties(global-color-sampling-contract PROPERTIES FIXTURES_REQUIRED global-color-sampling-oracle)
endif()
if(WIN32)
  add_library(moon-screen-color STATIC src/system_screen_color.cpp)
  target_include_directories(moon-screen-color PUBLIC src)
  target_compile_definitions(moon-screen-color PRIVATE NOMINMAX)
  target_link_libraries(moon-screen-color PRIVATE gdi32 user32)
  add_executable(screen-color-tests tests/system_screen_color_test.cpp)
  target_compile_definitions(screen-color-tests PRIVATE NOMINMAX)
  target_link_libraries(screen-color-tests PRIVATE moon-screen-color dwmapi)
  add_test(NAME screen-color COMMAND screen-color-tests)
  set_tests_properties(screen-color PROPERTIES RUN_SERIAL TRUE)
endif()

add_executable(timeline-model-tests tests/timeline_model_test.cpp)
target_link_libraries(timeline-model-tests PRIVATE moon-core)
add_test(NAME timeline-model COMMAND timeline-model-tests)

add_executable(recent-colors-tests tests/recent_colors_test.cpp)
target_link_libraries(recent-colors-tests PRIVATE moon-core)
add_test(NAME recent-colors COMMAND recent-colors-tests)
add_executable(color-value-ui-tests tests/color_value_ui_test.cpp)
target_include_directories(color-value-ui-tests PRIVATE src)
add_test(NAME color-value-ui COMMAND color-value-ui-tests)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME color-editor-live-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-color-editor-live-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/color-editor-live-oracle.txt")
  set_tests_properties(color-editor-live-oracle PROPERTIES FIXTURES_SETUP color-editor-live-oracle)
  add_test(NAME color-editor-live-contract COMMAND color-value-ui-tests "${CMAKE_CURRENT_BINARY_DIR}/color-editor-live-oracle.txt")
  set_tests_properties(color-editor-live-contract PROPERTIES FIXTURES_REQUIRED color-editor-live-oracle)
endif()
add_executable(color-editor-modes-tests tests/color_editor_modes_test.cpp)
target_include_directories(color-editor-modes-tests PRIVATE src)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME color-editor-modes-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-color-editor-modes-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/color-editor-modes-oracle.txt")
  set_tests_properties(color-editor-modes-oracle PROPERTIES FIXTURES_SETUP color-editor-modes-oracle)
  add_test(NAME color-editor-modes COMMAND color-editor-modes-tests "${CMAKE_CURRENT_BINARY_DIR}/color-editor-modes-oracle.txt")
  set_tests_properties(color-editor-modes PROPERTIES FIXTURES_REQUIRED color-editor-modes-oracle)
endif()

add_executable(layer-compositor-tests tests/layer_compositor_test.cpp)
target_link_libraries(layer-compositor-tests PRIVATE moon-core)
add_test(NAME layer-compositor COMMAND layer-compositor-tests)

add_executable(indexed-runtime-tests tests/indexed_runtime_test.cpp)
target_link_libraries(indexed-runtime-tests PRIVATE moon-core)
add_executable(indexed-pixel-edit-tests tests/indexed_pixel_edit_test.cpp)
target_link_libraries(indexed-pixel-edit-tests PRIVATE moon-core)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME indexed-pixel-edit-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-pixel-edit-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-pixel-edit-oracle.txt")
  set_tests_properties(indexed-pixel-edit-oracle PROPERTIES FIXTURES_SETUP indexed-pixel-edit)
  add_test(NAME indexed-pixel-edit COMMAND indexed-pixel-edit-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-pixel-edit-oracle.txt")
  set_tests_properties(indexed-pixel-edit PROPERTIES FIXTURES_REQUIRED indexed-pixel-edit)
  add_test(NAME indexed-runtime-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-indexed-runtime-oracle.cjs" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/indexed-runtime-oracle.txt")
  set_tests_properties(indexed-runtime-oracle PROPERTIES FIXTURES_SETUP indexed-runtime)
  add_test(NAME indexed-runtime COMMAND indexed-runtime-tests "${CMAKE_CURRENT_BINARY_DIR}/indexed-runtime-oracle.txt")
  set_tests_properties(indexed-runtime PROPERTIES FIXTURES_REQUIRED indexed-runtime)
endif()

add_executable(menu-catalog-tests tests/menu_catalog_test.cpp)
target_link_libraries(menu-catalog-tests PRIVATE moon-core)
add_test(NAME menu-catalog COMMAND menu-catalog-tests)

# Keep test-owned temporary files inside the native build directory.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
get_property(MOON_TESTS DIRECTORY PROPERTY TESTS)
set_tests_properties(${MOON_TESTS} PROPERTIES
  ENVIRONMENT "TMP=${CMAKE_CURRENT_BINARY_DIR}/test-tmp;TEMP=${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
if(MOONSPRITE_BUILD_APP)
  foreach(test IN ITEMS shared-dialog-geometry-ui folder-browser-ui)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/${test}")
    set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "LOCALAPPDATA=${CMAKE_CURRENT_BINARY_DIR}/test-tmp/${test}")
  endforeach()
endif()

add_executable(image-brush-tests tests/image_brush_test.cpp tests/image_brush_modes_test.cpp)
target_link_libraries(image-brush-tests PRIVATE moon-core)
add_test(NAME image-brush COMMAND image-brush-tests)
# Embed unchanged legacy example bytes, including original line endings.
set(MOON_LUA_EXAMPLE "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/scripts/moon-phase.lua")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MOON_LUA_EXAMPLE}")
file(READ "${MOON_LUA_EXAMPLE}" MOON_LUA_EXAMPLE_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," MOON_LUA_EXAMPLE_BYTES "${MOON_LUA_EXAMPLE_HEX}")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/lua_builtin_example.h" CONTENT "#pragma once\n#include <vector>\n#include <cstdint>\nnamespace moon::script { inline const std::vector<std::uint8_t>& builtinExample(){static const std::vector<std::uint8_t> bytes={${MOON_LUA_EXAMPLE_BYTES}};return bytes;} }\n" @ONLY)
add_executable(lua-script-directory-tests tests/lua_script_directory_test.cpp)
target_include_directories(lua-script-directory-tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(lua-script-directory-tests PRIVATE moon-project-reader windowsapp shell32)
add_test(NAME lua-script-directory COMMAND lua-script-directory-tests "${CMAKE_CURRENT_BINARY_DIR}/lua-script-test-owned" "${MOON_LUA_EXAMPLE}")
add_executable(extension-contributions-tests tests/extension_contributions_test.cpp)
target_link_libraries(extension-contributions-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-contributions COMMAND extension-contributions-tests)
add_executable(extension-runtime-directory-tests tests/extension_runtime_directory_test.cpp)
target_include_directories(extension-runtime-directory-tests PRIVATE src)
target_link_libraries(extension-runtime-directory-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-runtime-directory COMMAND extension-runtime-directory-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-directory-test-owned")
add_executable(extension-resources-tests tests/extension_resources_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-resources-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-resources COMMAND extension-resources-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-resource-test-owned")
add_executable(extension-session-host-tests tests/extension_session_host_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-session-host-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-session-host COMMAND extension-session-host-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-form-image-tests tests/extension_form_image_test.cpp src/extension_form_image.cpp)
target_include_directories(extension-form-image-tests PRIVATE src)
target_link_libraries(extension-form-image-tests PRIVATE ui-lib windowsapp)
add_test(NAME extension-form-image COMMAND extension-form-image-tests)
add_executable(extension-form-files-tests tests/extension_form_files_test.cpp)
target_link_libraries(extension-form-files-tests PRIVATE moon-project-reader windowsapp comdlg32)
add_test(NAME extension-form-files COMMAND extension-form-files-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-form-state-tests tests/extension_form_state_test.cpp)
target_include_directories(extension-form-state-tests PRIVATE src)
target_link_libraries(extension-form-state-tests PRIVATE windowsapp)
add_test(NAME extension-form-state COMMAND extension-form-state-tests)
add_executable(extension-capabilities-tests tests/extension_capabilities_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-capabilities-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-capabilities COMMAND extension-capabilities-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned" "${CMAKE_CURRENT_SOURCE_DIR}/legacy")
add_executable(extension-windows-tests tests/extension_windows_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-windows-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-windows COMMAND extension-windows-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-diagnostics-tests tests/extension_diagnostics_test.cpp src/extension_storage.cpp src/runtime_diagnostics.cpp)
target_link_libraries(extension-diagnostics-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-diagnostics COMMAND extension-diagnostics-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-network-tests tests/extension_network_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-network-tests PRIVATE moon-project-reader windowsapp ws2_32)
add_test(NAME extension-network COMMAND extension-network-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-request-host-tests tests/extension_request_host_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-request-host-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-request-host COMMAND extension-request-host-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-storage-tests tests/extension_storage_test.cpp src/extension_storage.cpp)
target_link_libraries(extension-storage-tests PRIVATE moon-project-reader windowsapp)
add_test(NAME extension-storage COMMAND extension-storage-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-storage-test-owned")
add_executable(extension-event-lifecycle-tests tests/extension_event_lifecycle_test.cpp)
target_include_directories(extension-event-lifecycle-tests PRIVATE src)
add_test(NAME extension-event-lifecycle COMMAND extension-event-lifecycle-tests)
add_executable(extension-runtime-tests tests/extension_runtime_test.cpp)
target_include_directories(extension-runtime-tests PRIVATE src)
add_test(NAME extension-runtime COMMAND extension-runtime-tests)
add_executable(extension-contract-session-tests tests/extension_contract_session_test.cpp)
target_include_directories(extension-contract-session-tests PRIVATE src)
add_test(NAME extension-contract-session COMMAND extension-contract-session-tests)
add_executable(extension-locale-filedrop-tests tests/extension_locale_filedrop_test.cpp)
target_include_directories(extension-locale-filedrop-tests PRIVATE src)
add_test(NAME extension-locale-filedrop COMMAND extension-locale-filedrop-tests)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME extension-filedrop-legacy-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify-extension-file-drop.cjs" "$<TARGET_FILE:extension-locale-filedrop-tests>")
  set_tests_properties(extension-filedrop-legacy-oracle PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
add_executable(extension-host-lifecycle-tests tests/extension_host_lifecycle_test.cpp)
target_include_directories(extension-host-lifecycle-tests PRIVATE src)
add_test(NAME extension-host-lifecycle COMMAND extension-host-lifecycle-tests)

add_executable(cel-selection-clipboard-tests tests/cel_selection_clipboard_test.cpp)
target_link_libraries(cel-selection-clipboard-tests PRIVATE moon-core)
if(WIN32)
  target_link_libraries(cel-selection-clipboard-tests PRIVATE moon-atomic-file)
endif()
if(MSVC)
  # Large existing main and nested oracle fixtures exceed the former 2MiB
  # test reserve (0xC00000FD before assertions). Production keeps its default.
  target_link_options(cel-selection-clipboard-tests PRIVATE /STACK:8388608)
endif()
add_test(NAME cel-selection-clipboard COMMAND cel-selection-clipboard-tests)

add_executable(color-value-tests tests/color_value_test.cpp)
target_include_directories(color-value-tests PRIVATE src)
add_test(NAME color-values-legacy COMMAND color-value-tests)

add_executable(editor-preferences-tests tests/editor_preferences_test.cpp)
target_include_directories(editor-preferences-tests PRIVATE src)
add_test(NAME editor-preferences COMMAND editor-preferences-tests)

add_executable(preferences-history-tests tests/preferences_history_test.cpp)
target_link_libraries(preferences-history-tests PRIVATE moon-core)
add_test(NAME preferences-history COMMAND preferences-history-tests)

add_executable(cel-properties-tests tests/cel_properties_test.cpp)
target_link_libraries(cel-properties-tests PRIVATE moon-project-reader)
add_test(NAME cel-properties COMMAND cel-properties-tests)
add_executable(color-picker-scheme-tests tests/color_picker_scheme_test.cpp)
target_include_directories(color-picker-scheme-tests PRIVATE src)
add_test(NAME color-picker-scheme COMMAND color-picker-scheme-tests)

add_executable(layer-blend-tests tests/layer_blend_test.cpp)
target_link_libraries(layer-blend-tests PRIVATE moon-project-reader)
add_test(NAME layer-blend COMMAND layer-blend-tests)
add_executable(color-picker-wheel-tests tests/color_picker_wheel_test.cpp)
target_include_directories(color-picker-wheel-tests PRIVATE src)
add_test(NAME color-picker-wheel COMMAND color-picker-wheel-tests)

add_executable(color-picker-normal-map-tests tests/color_picker_normal_map_test.cpp)
target_include_directories(color-picker-normal-map-tests PRIVATE src)
add_test(NAME color-picker-normal-map COMMAND color-picker-normal-map-tests)
add_executable(layer-metadata-tests tests/layer_metadata_test.cpp)
target_link_libraries(layer-metadata-tests PRIVATE moon-project-reader)
add_test(NAME layer-metadata COMMAND layer-metadata-tests)
add_executable(pixel-grid-tests tests/pixel_grid_test.cpp)
target_link_libraries(pixel-grid-tests PRIVATE moon-project-reader)
add_test(NAME pixel-grid COMMAND pixel-grid-tests)

add_executable(animation-crossfade-tests tests/animation_crossfade_test.cpp)
target_link_libraries(animation-crossfade-tests PRIVATE moon-project-reader)
add_test(NAME animation-crossfade COMMAND animation-crossfade-tests)
add_executable(color-picker-moon-ring-tests tests/color_picker_moon_ring_test.cpp)
target_include_directories(color-picker-moon-ring-tests PRIVATE src)
add_test(NAME color-picker-moon-ring COMMAND color-picker-moon-ring-tests)

add_executable(animation-morph-tests tests/animation_morph_test.cpp)
target_link_libraries(animation-morph-tests PRIVATE moon-project-reader)
add_test(NAME animation-morph COMMAND animation-morph-tests)
add_executable(color-picker-quantization-tests tests/color_picker_quantization_test.cpp)
target_include_directories(color-picker-quantization-tests PRIVATE src)
add_test(NAME color-picker-quantization COMMAND color-picker-quantization-tests)

add_executable(animation-transform-tests tests/animation_transform_test.cpp)
target_link_libraries(animation-transform-tests PRIVATE moon-project-reader)
add_test(NAME animation-transform COMMAND animation-transform-tests)
add_executable(tween-canvas-limits-tests tests/tween_canvas_limits_test.cpp)
target_link_libraries(tween-canvas-limits-tests PRIVATE moon-project-reader windowsapp)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME tween-canvas-limits-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-tween-canvas-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/tween-canvas-owned/oracle.json")
  set_tests_properties(tween-canvas-limits-oracle PROPERTIES FIXTURES_SETUP tween_canvas_oracle)
  add_test(NAME tween-canvas-limits COMMAND tween-canvas-limits-tests "${CMAKE_CURRENT_BINARY_DIR}/tween-canvas-owned/oracle.json")
  set_tests_properties(tween-canvas-limits PROPERTIES FIXTURES_REQUIRED tween_canvas_oracle)
endif()

add_executable(grid-snap-tests tests/grid_snap_test.cpp)
target_link_libraries(grid-snap-tests PRIVATE moon-core)
add_test(NAME grid-snap COMMAND grid-snap-tests)
add_executable(raster-geometry-tests tests/raster_geometry_test.cpp)
target_link_libraries(raster-geometry-tests PRIVATE moon-core)
add_test(NAME raster-geometry COMMAND raster-geometry-tests)

add_executable(document-raster-history-tests tests/document_raster_history_test.cpp)
target_link_libraries(document-raster-history-tests PRIVATE moon-core)
if(MSVC)
  # The shared shape fixtures exceed the default Windows 1 MiB test stack.
  target_link_options(document-raster-history-tests PRIVATE /STACK:4194304)
endif()
add_test(NAME document-raster-history COMMAND document-raster-history-tests)

if(TARGET clip)
  add_executable(clipboard-document-tests tests/clipboard_document_test.cpp)
  target_link_libraries(clipboard-document-tests PRIVATE moon-core clip)
  add_test(NAME clipboard-document COMMAND clipboard-document-tests)
  add_executable(large-creation-tests tests/large_creation_test.cpp)
  target_link_libraries(large-creation-tests PRIVATE moon-project-reader clip)
  add_test(NAME large-creation COMMAND large-creation-tests "${CMAKE_CURRENT_BINARY_DIR}/large-creation-test-owned")
endif()

# Recovery session is widget-free and can be exercised without the desktop host.
if(TARGET moon-project-reader)
  add_executable(editor-recovery-tests tests/editor_recovery_test.cpp src/editor_recovery.cpp src/recovery_store.cpp)
  target_link_libraries(editor-recovery-tests PRIVATE moon-project-reader moon-atomic-file zlibstatic)
  target_compile_definitions(editor-recovery-tests PRIVATE NOMINMAX MOONSPRITE_RECOVERY_COMMIT_TEST)
  add_test(NAME editor-recovery COMMAND editor-recovery-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/editor-recovery-owned")
  add_test(NAME saved-recovery-cleanup COMMAND editor-recovery-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/saved-recovery-cleanup-owned" --saved-cleanup-only)
  set_tests_properties(saved-recovery-cleanup PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
  set_tests_properties(editor-recovery PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
endif()
if(Python3_Interpreter_FOUND)
  add_test(NAME editor-boundaries COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-editor-boundaries.py")
endif()

add_executable(canvas-resize-tests tests/canvas_resize_test.cpp)
target_link_libraries(canvas-resize-tests PRIVATE moon-project-reader)
add_test(NAME canvas-resize COMMAND canvas-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/canvas-resize-owned")
add_executable(tile-canvas-resize-tests tests/tile_canvas_resize_test.cpp)
target_link_libraries(tile-canvas-resize-tests PRIVATE moon-project-reader)
add_test(NAME tile-canvas-resize COMMAND tile-canvas-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/tile-canvas-resize-owned")
add_executable(large-resize-tests tests/large_resize_test.cpp)
target_link_libraries(large-resize-tests PRIVATE moon-project-reader)
add_test(NAME large-resize COMMAND large-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/large-resize-test-owned")
add_executable(filter-presets-tests tests/filter_presets_test.cpp src/editor_recovery.cpp)
target_link_libraries(filter-presets-tests PRIVATE moon-project-reader)
target_compile_definitions(filter-presets-tests PRIVATE NOMINMAX)
add_test(NAME filter-presets COMMAND filter-presets-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/filter-presets-owned")
if(MOON_NODE_EXECUTABLE)
  add_test(NAME filter-canvas-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-filter-canvas-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/filter-canvas-oracle.txt")
  set_tests_properties(filter-canvas-oracle PROPERTIES FIXTURES_SETUP filter_canvas_oracle)
  add_test(NAME filter-canvas COMMAND filter-presets-tests --wide "${CMAKE_CURRENT_BINARY_DIR}/filter-canvas-oracle.txt")
  set_tests_properties(filter-canvas PROPERTIES FIXTURES_REQUIRED filter_canvas_oracle)
endif()
add_executable(layer-panel-tree-tests tests/layer_panel_tree_test.cpp)
target_link_libraries(layer-panel-tree-tests PRIVATE moon-core)
add_test(NAME layer-panel-tree COMMAND layer-panel-tree-tests)
add_executable(layer-group-compositor-tests tests/layer_group_compositor_test.cpp)
target_link_libraries(layer-group-compositor-tests PRIVATE moon-core)
add_test(NAME layer-group-compositor COMMAND layer-group-compositor-tests)
add_executable(layer-group-io-tests tests/layer_group_io_test.cpp)
target_link_libraries(layer-group-io-tests PRIVATE moon-project-reader)
add_test(NAME layer-group-io COMMAND layer-group-io-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/group-foundation-owned")

add_executable(document-layer-groups-tests tests/document_layer_groups_test.cpp)
target_link_libraries(document-layer-groups-tests PRIVATE moon-core)
add_test(NAME document-layer-groups COMMAND document-layer-groups-tests)

add_executable(document-layer-group-structure-tests tests/document_layer_group_structure_test.cpp)
target_link_libraries(document-layer-group-structure-tests PRIVATE moon-core)
add_test(NAME document-layer-group-structure COMMAND document-layer-group-structure-tests)

add_executable(reference-images-tests tests/reference_images_test.cpp)
target_link_libraries(reference-images-tests PRIVATE moon-project-reader)
target_compile_definitions(reference-images-tests PRIVATE NOMINMAX)
add_test(NAME reference-images COMMAND reference-images-tests)

add_executable(canvas-references-tests tests/canvas_references_test.cpp)
target_link_libraries(canvas-references-tests PRIVATE moon-project-reader moon-pattern-import)
target_compile_definitions(canvas-references-tests PRIVATE NOMINMAX)
if(MOON_NODE_EXECUTABLE)
  add_test(NAME canvas-reference-oracle COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-canvas-reference-oracle.cjs" "${CMAKE_CURRENT_BINARY_DIR}/canvas-reference-oracle.txt")
  set_tests_properties(canvas-reference-oracle PROPERTIES FIXTURES_SETUP canvas-reference-oracle)
  add_test(NAME canvas-references COMMAND canvas-references-tests "${CMAKE_CURRENT_BINARY_DIR}/canvas-reference-oracle.txt" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/pattern-extra-formats")
  set_tests_properties(canvas-references PROPERTIES FIXTURES_REQUIRED canvas-reference-oracle)
endif()
if(MOONSPRITE_BUILD_APP)
  add_test(NAME canvas-references-ui COMMAND moonsprite-native --canvas-references-check)
  set_tests_properties(canvas-references-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

add_executable(history-panel-tests tests/history_panel_test.cpp)
target_link_libraries(history-panel-tests PRIVATE moon-core)
add_test(NAME history-panel COMMAND history-panel-tests)

add_library(moon-usage-statistics src/usage_statistics.cpp)
target_include_directories(moon-usage-statistics PUBLIC src)
target_compile_definitions(moon-usage-statistics PRIVATE NOMINMAX)
target_link_libraries(moon-usage-statistics PUBLIC windowsapp runtimeobject)
add_executable(usage-statistics-tests tests/usage_statistics_test.cpp)
target_link_libraries(usage-statistics-tests PRIVATE moon-usage-statistics)
add_test(NAME usage-statistics COMMAND usage-statistics-tests)

add_executable(alignment-tests tests/alignment_test.cpp)
target_link_libraries(alignment-tests PRIVATE moon-core)
add_test(NAME alignment COMMAND alignment-tests)

add_executable(shortcuts-tests tests/shortcuts_test.cpp)
target_link_libraries(shortcuts-tests PRIVATE moon-core windowsapp runtimeobject)
target_compile_definitions(shortcuts-tests PRIVATE NOMINMAX)
add_test(NAME shortcuts COMMAND shortcuts-tests)
target_sources(moon-core PRIVATE src/text_raster.cpp)
add_executable(text-raster-tests tests/text_raster_test.cpp)
target_link_libraries(text-raster-tests PRIVATE moon-core)
add_test(NAME text-raster COMMAND text-raster-tests)
if(WIN32)
  target_sources(moon-project-reader PRIVATE src/text_font_service.cpp)
  target_link_libraries(moon-project-reader PRIVATE dwrite)
  add_executable(text-font-tests tests/text_font_test.cpp)
  target_link_libraries(text-font-tests PRIVATE moon-project-reader)
  add_test(NAME text-font COMMAND text-font-tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/text-fonts" "${CMAKE_CURRENT_BINARY_DIR}")
endif()
add_executable(move-click-flash-tests tests/move_click_flash_test.cpp)
target_link_libraries(move-click-flash-tests PRIVATE moon-core)
add_test(NAME move-click-flash COMMAND move-click-flash-tests)

if(WIN32)
 add_executable(text-document-tests tests/text_document_test.cpp)
 target_link_libraries(text-document-tests PRIVATE moon-project-reader)
 add_test(NAME text-document COMMAND text-document-tests)
endif()

add_executable(preview-panel-tests tests/preview_panel_test.cpp)
target_link_libraries(preview-panel-tests PRIVATE moon-core)
add_test(NAME preview-panel COMMAND preview-panel-tests)

add_executable(tablet-assist-tests tests/tablet_assist_test.cpp)
target_include_directories(tablet-assist-tests PRIVATE src)
add_test(NAME tablet-assist COMMAND tablet-assist-tests)


if(WIN32)
 add_executable(document-slices-tests tests/document_slices_test.cpp)
 target_link_libraries(document-slices-tests PRIVATE moon-project-reader)
 add_test(NAME document-slices COMMAND document-slices-tests)
endif()
add_executable(canvas-rotation-tests tests/canvas_rotation_test.cpp)
target_include_directories(canvas-rotation-tests PRIVATE src)
add_test(NAME canvas-rotation COMMAND canvas-rotation-tests)

add_executable(runtime-diagnostics-tests tests/runtime_diagnostics_test.cpp src/runtime_diagnostics.cpp)
target_include_directories(runtime-diagnostics-tests PRIVATE src)
add_test(NAME runtime-diagnostics COMMAND runtime-diagnostics-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/runtime-diagnostics-owned")

target_sources(moon-core PRIVATE src/document_background.cpp src/document_rollback.cpp)
target_sources(moon-project-reader PRIVATE src/project_backup.cpp)
add_executable(document-background-tests tests/document_background_test.cpp)
target_link_libraries(document-background-tests PRIVATE moon-project-reader)
add_test(NAME document-background COMMAND document-background-tests)
add_executable(text-rasterization-tests tests/text_rasterization_test.cpp)
target_link_libraries(text-rasterization-tests PRIVATE moon-project-reader)
add_test(NAME text-rasterization COMMAND text-rasterization-tests)

target_sources(moon-core PRIVATE src/timeline_linked_layers.cpp)

target_sources(moon-core PRIVATE src/document_linked_layers.cpp)
add_executable(project-information-tests tests/project_information_test.cpp)
target_link_libraries(project-information-tests PRIVATE moon-project-reader)
add_test(NAME project-information COMMAND project-information-tests)
add_executable(linked-layers-tests tests/linked_layers_test.cpp)
target_link_libraries(linked-layers-tests PRIVATE moon-project-reader)
add_test(NAME linked-layers COMMAND linked-layers-tests)

target_sources(moon-core PRIVATE src/attached_masks.cpp)

target_sources(moon-core PRIVATE src/document_attached_masks.cpp)

add_executable(attached-masks-tests tests/attached_masks_test.cpp)
target_link_libraries(attached-masks-tests PRIVATE moon-project-reader)
add_test(NAME attached-masks COMMAND attached-masks-tests)

add_executable(release-notes-tests tests/release_notes_test.cpp)
target_include_directories(release-notes-tests PRIVATE src)
add_test(NAME release-notes COMMAND release-notes-tests)

target_sources(moon-project-reader PRIVATE src/aseprite_document.cpp src/aseprite_decode.cpp src/aseprite_encode.cpp)
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_aseprite.cpp src/editor_attached_masks.cpp src/editor_timelapse.cpp)
endif()
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_tilemap.cpp src/editor_brush_library.cpp)
endif()
add_executable(aseprite-io-tests tests/aseprite_io_test.cpp)
target_link_libraries(aseprite-io-tests PRIVATE moon-project-reader zlibstatic)
target_include_directories(aseprite-io-tests PRIVATE "${DEPS}/zlib" "${CMAKE_CURRENT_BINARY_DIR}/deps/zlib")
add_test(NAME aseprite-io COMMAND aseprite-io-tests)

if(TARGET moonsprite-native)
 target_sources(moonsprite-native PRIVATE src/editor_aseprite_save.cpp src/editor_large_image_io.cpp)
 add_executable(aseprite-save-policy-tests tests/aseprite_save_policy_test.cpp)
 target_link_libraries(aseprite-save-policy-tests PRIVATE moon-project-reader)
 add_test(NAME aseprite-save-policy COMMAND aseprite-save-policy-tests)
endif()

add_executable(recent-projects-tests tests/recent_projects_test.cpp)
target_include_directories(recent-projects-tests PRIVATE src)
add_test(NAME recent-projects COMMAND recent-projects-tests)

add_executable(mask-resize-tests tests/mask_resize_test.cpp)
target_link_libraries(mask-resize-tests PRIVATE moon-project-reader)
add_test(NAME mask-resize COMMAND mask-resize-tests "${CMAKE_CURRENT_BINARY_DIR}/test-tmp/mask-resize-owned")

add_executable(tilemap-document-tests tests/tilemap_document_test.cpp)
target_link_libraries(tilemap-document-tests PRIVATE moon-core)
if(MSVC)
  # This regression suite holds multiple complete Document fixtures per scenario.
  target_link_options(tilemap-document-tests PRIVATE /STACK:8388608)
endif()
add_test(NAME tilemap-document COMMAND tilemap-document-tests)

# Named workspaces reuse the editor docking/persistence implementation.
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_workspace_presets.cpp src/native_workspace_import.cpp src/native_home_import.cpp src/editor_preferences_import.cpp)
  target_sources(moonsprite-native PRIVATE src/native_window_state.cpp)
  target_sources(moonsprite-native PRIVATE src/component_library_dialog.cpp)
endif()
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_tool_rail_smoke.cpp)
endif()

target_sources(moon-core PRIVATE src/document_liquify.cpp)

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_liquify.cpp)
endif()

add_executable(liquify-tests tests/liquify_test.cpp)
target_link_libraries(liquify-tests PRIVATE moon-core)
add_test(NAME liquify COMMAND liquify-tests)

target_sources(moon-core PRIVATE src/document_dynamics.cpp)

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_dynamics.cpp)
endif()
add_executable(brush-dynamics-tests tests/brush_dynamics_test.cpp)
target_link_libraries(brush-dynamics-tests PRIVATE moon-core)
add_test(NAME brush-dynamics COMMAND brush-dynamics-tests)
add_executable(isometric-stroke-tests tests/isometric_stroke_test.cpp)
target_link_libraries(isometric-stroke-tests PRIVATE moon-project-reader)
if(MSVC)
  target_link_options(isometric-stroke-tests PRIVATE /STACK:8388608)
endif()
add_test(NAME isometric-stroke COMMAND isometric-stroke-tests)
if(TARGET moonsprite-native)
  add_test(NAME isometric-ui COMMAND moonsprite-native --isometric-check)
  set_tests_properties(isometric-ui PROPERTIES RUN_SERIAL TRUE TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

add_executable(symmetry-content-tests tests/symmetry_content_test.cpp)
target_link_libraries(symmetry-content-tests PRIVATE moon-core)
add_test(NAME symmetry-content COMMAND symmetry-content-tests)

add_executable(symmetry-scale-tests tests/symmetry_scale_test.cpp)
target_link_libraries(symmetry-scale-tests PRIVATE moon-core)
add_test(NAME symmetry-scale COMMAND symmetry-scale-tests)

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_image_brush_modes.cpp)
endif()

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_smooth_ranges.cpp src/editor_tool_parameter_ranges.cpp src/editor_tool_parameter_drafts.cpp src/editor_dynamics_draft.cpp)
endif()

add_executable(symmetry-rotation-tests tests/symmetry_rotation_test.cpp)
target_link_libraries(symmetry-rotation-tests PRIVATE moon-core)
add_test(NAME symmetry-rotation COMMAND symmetry-rotation-tests)
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_symmetry_rotation.cpp)
endif()

add_executable(symmetry-shear-tests tests/symmetry_shear_test.cpp)
target_link_libraries(symmetry-shear-tests PRIVATE moon-core)
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_symmetry_shear.cpp)
endif()
if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/quick_command_preferences.cpp src/quick_command_bar.cpp src/editor_quick_commands.cpp)
endif()

add_executable(symmetry-alpha-tests tests/symmetry_alpha_test.cpp)
target_link_libraries(symmetry-alpha-tests PRIVATE moon-core)
add_test(NAME symmetry-alpha COMMAND symmetry-alpha-tests)

add_executable(gallery-projects-tests tests/gallery_projects_test.cpp)
target_include_directories(gallery-projects-tests PRIVATE src)
add_test(NAME gallery-projects COMMAND gallery-projects-tests "${CMAKE_CURRENT_BINARY_DIR}/gallery-test-owned" "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/示例.moonsprite")

add_executable(home-sections-tests tests/home_sections_test.cpp)
target_include_directories(home-sections-tests PRIVATE src)
add_test(NAME home-sections COMMAND home-sections-tests)

add_executable(home-banner-tests tests/home_banner_test.cpp)
target_include_directories(home-banner-tests PRIVATE src)
add_test(NAME home-banner COMMAND home-banner-tests)

add_executable(recovery-display-tests tests/recovery_display_test.cpp)
target_include_directories(recovery-display-tests PRIVATE src)
target_compile_definitions(recovery-display-tests PRIVATE NOMINMAX)
add_test(NAME recovery-display COMMAND recovery-display-tests)

# NewDocumentDialog optional clipboard-size probing and legacy selection policy.
target_sources(moon-core PRIVATE src/new_document_clipboard.cpp)
add_executable(new-document-clipboard-tests tests/new_document_clipboard_test.cpp)
target_link_libraries(new-document-clipboard-tests PRIVATE moon-core)
add_test(NAME new-document-clipboard COMMAND new-document-clipboard-tests)

set_tests_properties(new-document-clipboard PROPERTIES TIMEOUT 30)

add_executable(sheet-import-preview-tests tests/sheet_import_preview_test.cpp)
target_link_libraries(sheet-import-preview-tests PRIVATE moon-core)
add_test(NAME sheet-import-preview COMMAND sheet-import-preview-tests)

add_executable(outline-samples-tests tests/outline_samples_test.cpp src/outline_samples.cpp)
target_include_directories(outline-samples-tests PRIVATE src)
add_test(NAME outline-samples COMMAND outline-samples-tests)

target_sources(moon-core PRIVATE src/outline_samples.cpp src/document_outline.cpp)
add_executable(outline-document-tests tests/outline_document_test.cpp)
target_link_libraries(outline-document-tests PRIVATE moon-project-reader)
add_test(NAME outline-document COMMAND outline-document-tests)

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_outline.cpp)
endif()

# Compile the original Rust Lua/MSE core without Tauri/WebView. The native
# application will link this library when document/result/UI adapters are ready.
if(WIN32)
  add_library(moon-lua-invocation STATIC src/lua_script_invocation.cpp src/lua_script_result.cpp src/lua_mse_snapshot.cpp)
  target_link_libraries(moon-lua-invocation PUBLIC moon-core windowsapp)
endif()
find_program(MOON_CARGO_EXECUTABLE cargo)
if(WIN32 AND MOON_CARGO_EXECUTABLE)
  add_custom_target(thumbnail-provider
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build-thumbnail-provider.ps1" -Action Build -Offline
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
  if(TARGET moonsprite-native)
    add_dependencies(moonsprite-native thumbnail-provider)
  endif()
  if(TARGET project-save-tests)
    target_sources(project-save-tests PRIVATE tests/shell_thumbnail_check.cpp)
    target_link_libraries(project-save-tests PRIVATE ole32 shlwapi gdi32)
    add_dependencies(project-save-tests thumbnail-provider)
  endif()
  add_custom_target(lua-runtime
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build-lua-runtime.ps1" -Action Build
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
  add_library(moon-lua-runtime STATIC IMPORTED)
  set_target_properties(moon-lua-runtime PROPERTIES IMPORTED_LOCATION "${CMAKE_CURRENT_BINARY_DIR}/lua-runtime/release/moonsprite_lua_runtime.lib")
  add_dependencies(moon-lua-runtime lua-runtime)
  if(TARGET moonsprite-native)
    target_link_libraries(moonsprite-native PRIVATE moon-lua-invocation moon-lua-runtime ws2_32 userenv bcrypt ntdll advapi32)
  endif()
  add_executable(lua-runtime-ffi-tests tests/lua_runtime_ffi_test.cpp)
  target_include_directories(lua-runtime-ffi-tests PRIVATE src)
  target_link_libraries(lua-runtime-ffi-tests PRIVATE moon-lua-runtime ws2_32 userenv bcrypt ntdll advapi32)
  add_test(NAME lua-runtime-ffi COMMAND lua-runtime-ffi-tests)
  add_executable(lua-script-runtime-tests tests/lua_script_runtime_test.cpp)
  target_include_directories(lua-script-runtime-tests PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_link_libraries(lua-script-runtime-tests PRIVATE moon-lua-runtime moon-project-reader windowsapp shell32 ws2_32 userenv bcrypt ntdll advapi32)
  add_test(NAME lua-script-runtime COMMAND lua-script-runtime-tests "${CMAKE_CURRENT_BINARY_DIR}/lua-script-runtime-test-owned")
  add_executable(lua-script-invocation-tests tests/lua_script_invocation_test.cpp)
  # Integration fixtures and nested native capture/receive calls exceed the
  # default 1 MiB Windows test stack (STATUS_STACK_OVERFLOW 0xc00000fd).
  target_link_options(lua-script-invocation-tests PRIVATE /STACK:4194304)
  target_include_directories(lua-script-invocation-tests PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_link_libraries(lua-script-invocation-tests PRIVATE moon-lua-invocation moon-lua-runtime moon-project-reader windowsapp shell32 ws2_32 userenv bcrypt ntdll advapi32)
  add_test(NAME lua-script-invocation COMMAND lua-script-invocation-tests "${CMAKE_CURRENT_BINARY_DIR}/lua-script-invocation-test-owned")

  add_test(NAME lua-runtime COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build-lua-runtime.ps1" -Action Test -Offline)
endif()

# Application history scheduling is independent of Editor/UI/platform libraries.
add_executable(history-store-tests tests/history_store_test.cpp)
target_include_directories(history-store-tests PRIVATE src)
add_test(NAME history-store COMMAND history-store-tests)
add_executable(history-commands-tests tests/history_commands_test.cpp)
target_include_directories(history-commands-tests PRIVATE src)
add_test(NAME history-commands COMMAND history-commands-tests)

# Application preview services retain domain capture/publish checks without UI.
add_executable(atomic-write-tests tests/atomic_write_test.cpp)
target_include_directories(atomic-write-tests PRIVATE src)
add_test(NAME atomic-write COMMAND atomic-write-tests)
add_executable(task-stage-profile-tests tests/task_stage_profile_test.cpp)
target_include_directories(task-stage-profile-tests PRIVATE src)
add_test(NAME task-stage-profile COMMAND task-stage-profile-tests)
add_executable(layered-export-task-tests tests/layered_export_task_test.cpp)
target_link_libraries(layered-export-task-tests PRIVATE moon-project-reader)
add_test(NAME layered-export-task COMMAND layered-export-task-tests)
add_executable(batch-export-task-tests tests/batch_export_task_test.cpp)
target_link_libraries(batch-export-task-tests PRIVATE moon-core)
add_test(NAME batch-export-task COMMAND batch-export-task-tests)
add_executable(wand-preview-controller-tests tests/wand_preview_controller_test.cpp)
target_include_directories(wand-preview-controller-tests PRIVATE src)
add_test(NAME wand-preview-controller COMMAND wand-preview-controller-tests)
add_executable(preview-task-tests tests/preview_task_test.cpp)
target_include_directories(preview-task-tests PRIVATE src)
add_test(NAME preview-task COMMAND preview-task-tests)
add_executable(filter-preview-controllers-tests tests/filter_preview_controllers_test.cpp)
target_link_libraries(filter-preview-controllers-tests PRIVATE moon-core)
add_test(NAME filter-preview-controllers COMMAND filter-preview-controllers-tests)
add_executable(save-task-tests tests/save_task_test.cpp)
target_link_libraries(save-task-tests PRIVATE moon-core)
add_test(NAME save-task COMMAND save-task-tests)
add_executable(playback-session-tests tests/playback_session_test.cpp)
target_link_libraries(playback-session-tests PRIVATE moon-core)
add_test(NAME playback-session COMMAND playback-session-tests)
add_executable(document-animation-binding-tests tests/document_animation_binding_test.cpp)
target_link_libraries(document-animation-binding-tests PRIVATE moon-core)
add_test(NAME document-animation-binding COMMAND document-animation-binding-tests)
add_executable(document-recording-binding-tests tests/document_recording_binding_test.cpp)
target_link_libraries(document-recording-binding-tests PRIVATE moon-core)
add_test(NAME document-recording-binding COMMAND document-recording-binding-tests)
if(WIN32)
  add_library(moon-winrt-platform STATIC src/system_winrt_apartment.cpp)
  target_include_directories(moon-winrt-platform PUBLIC src)
  target_compile_definitions(moon-winrt-platform PRIVATE NOMINMAX)
  target_link_libraries(moon-winrt-platform PRIVATE windowsapp runtimeobject ole32)
  add_library(moon-system-text STATIC src/system_string_compare.cpp)
  target_include_directories(moon-system-text PUBLIC src)
  add_library(moon-system-clipboard STATIC src/system_clipboard_size.cpp)
  target_include_directories(moon-system-clipboard PUBLIC src)
  target_link_libraries(moon-system-clipboard PRIVATE user32)
  if(TARGET clipboard-document-tests)
    target_link_libraries(clipboard-document-tests PRIVATE moon-system-clipboard)
  endif()
  add_executable(system-clipboard-size-tests tests/system_clipboard_size_test.cpp)
  target_link_libraries(system-clipboard-size-tests PRIVATE moon-system-clipboard)
  add_test(NAME system-clipboard-size COMMAND system-clipboard-size-tests)
  set_tests_properties(system-clipboard-size PROPERTIES RUN_SERIAL TRUE TIMEOUT 30)
  if(TARGET moonsprite-native)
    target_link_libraries(moonsprite-native PRIVATE moon-system-clipboard moon-system-text)
  endif()
endif()

# Each public header is the only include in its own translation unit. These
# objects are never linked into an application or a replacement executable.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_document.cpp" CONTENT "#include \"document.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_timeline_model.cpp" CONTENT "#include \"timeline_model.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_new_document_clipboard.cpp" CONTENT "#include \"new_document_clipboard.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_store.cpp" CONTENT "#include \"history_store.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_replay.cpp" CONTENT "#include \"history_replay.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_commands.cpp" CONTENT "#include \"history_commands.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_task_poll_schedule.cpp" CONTENT "#include \"task_poll_schedule.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_atomic_write.cpp" CONTENT "#include \"atomic_write.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_captured_save.cpp" CONTENT "#include \"captured_save.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_task_stage_profile.cpp" CONTENT "#include \"task_stage_profile.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_layered_export_task.cpp" CONTENT "#include \"layered_export_task.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_batch_export_task.cpp" CONTENT "#include \"batch_export_task.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_wand_preview_controller.cpp" CONTENT "#include \"wand_preview_controller.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_preview_task.cpp" CONTENT "#include \"preview_task.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_filter_preview_controllers.cpp" CONTENT "#include \"filter_preview_controllers.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_ui_frame_capture.cpp" CONTENT "#include \"ui_frame_capture.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_system_clipboard_size.cpp" CONTENT "#include \"system_clipboard_size.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tool_session_state.cpp" CONTENT "#include \"tool_session_state.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_save_task.cpp" CONTENT "#include \"save_task.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_save_decision.cpp" CONTENT "#include \"save_decision.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_system_winrt_apartment.cpp" CONTENT "#include \"system_winrt_apartment.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_animation_change.cpp" CONTENT "#include \"animation_change.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_playback_session.cpp" CONTENT "#include \"playback_session.h\"\n" @ONLY)
add_library(core-public-headers-tests OBJECT
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_animation_change.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_playback_session.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_store.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_replay.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_system_winrt_apartment.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_save_task.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_save_decision.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tool_session_state.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_document.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_timeline_model.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_new_document_clipboard.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_history_commands.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_task_stage_profile.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_task_poll_schedule.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_atomic_write.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_captured_save.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_layered_export_task.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_batch_export_task.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_wand_preview_controller.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_preview_task.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_filter_preview_controllers.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_ui_frame_capture.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_system_clipboard_size.cpp"
)
target_include_directories(core-public-headers-tests PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(TARGET ui-lib)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_panel_host.cpp" CONTENT "#include \"extension_panel_host.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_menu_adapter.cpp" CONTENT "#include \"extension_menu_adapter.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_preferences.cpp" CONTENT "#include \"extension_preferences.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_install_dialog.cpp" CONTENT "#include \"extension_install_dialog.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_settings_dialog.cpp" CONTENT "#include \"extension_settings_dialog.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_editor.cpp" CONTENT "#include \"editor.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_preview_panel.cpp" CONTENT "#include \"preview_panel.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_floating_column_surface.cpp" CONTENT "#include \"floating_column_surface.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_dialog_background.cpp" CONTENT "#include \"dialog_background.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_floating_panel_geometry.cpp" CONTENT "#include \"floating_panel_geometry.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_reference_image_panel.cpp" CONTENT "#include \"reference_image_panel.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_free_tile_instances_panel.cpp" CONTENT "#include \"free_tile_instances_panel.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tileset_management_panel.cpp" CONTENT "#include \"tileset_management_panel.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_pixel_theme.cpp" CONTENT "#include \"pixel_theme.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_curve_editor_native.cpp" CONTENT "#include \"curve_editor_native.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_sprite_sheet_preview.cpp" CONTENT "#include \"sprite_sheet_preview.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tool_property_popup.cpp" CONTENT "#include \"tool_property_popup.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_loop_number_entry.cpp" CONTENT "#include \"loop_number_entry.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_frame_duration_palette_entry.cpp" CONTENT "#include \"frame_duration_palette_entry.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_layer_label_separator.cpp" CONTENT "#include \"layer_label_separator.h\"\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_interaction_profile.cpp" CONTENT "#include \"interaction_profile.h\"\n" @ONLY)
add_library(ui-public-headers-tests OBJECT
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_interaction_profile.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_pixel_theme.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_curve_editor_native.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_sprite_sheet_preview.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tool_property_popup.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_loop_number_entry.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_frame_duration_palette_entry.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_layer_label_separator.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_reference_image_panel.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_free_tile_instances_panel.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_tileset_management_panel.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_preview_panel.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_floating_column_surface.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_dialog_background.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_floating_panel_geometry.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_panel_host.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_menu_adapter.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_preferences.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_install_dialog.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_extension_settings_dialog.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/generated/public_header_editor.cpp"
)
target_include_directories(ui-public-headers-tests PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(ui-public-headers-tests PRIVATE ui-lib zlibstatic)
target_compile_definitions(ui-public-headers-tests PRIVATE NOMINMAX)
endif()

add_test(NAME editor-boundary-fixtures COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/editor_boundaries_test.py")
add_test(NAME architecture-boundary-fixtures COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/architecture_boundaries_test.py")
add_test(NAME architecture-boundaries COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-architecture-boundaries.py")
add_custom_target(architecture-checks
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-editor-boundaries.py"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-architecture-boundaries.py"
  DEPENDS core-public-headers-tests
  VERBATIM)
if(TARGET ui-public-headers-tests)
  add_dependencies(architecture-checks ui-public-headers-tests)
endif()
if(TARGET moonsprite-native)
  add_dependencies(moonsprite-native architecture-checks)
  target_sources(moonsprite-native PRIVATE src/native_extension_sprite.cpp src/editor_extension_sampling_check.cpp src/preview_panel.cpp src/floating_column_surface.cpp
    src/native_global_color_drag.cpp
    src/native_canvas_color_sampling.cpp
    src/pixel_theme.cpp
    src/curve_editor_native.cpp
    src/sprite_sheet_preview.cpp
    src/tool_property_popup.cpp
    src/loop_number_entry.cpp
    src/frame_duration_palette_entry.cpp
    src/layer_label_separator.cpp
  )
  target_link_libraries(moonsprite-native PRIVATE moon-screen-color)
endif()

# User-approved browser-free extension execution, QuickJS-ng 0.11.0 (MIT).
if(WIN32)
  set(MOON_QUICKJS_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/.cache/quickjs-ng-source/quickjs-6a9fe9af5ca0bf7c49ae697edef44864272317d1")
  if(NOT EXISTS "${MOON_QUICKJS_SOURCE}/quickjs.h")
    message(FATAL_ERROR "Run powershell -File scripts/bootstrap-quickjs.ps1")
  endif()
  set(QJS_BUILD_LIBC OFF CACHE BOOL "No OS modules" FORCE)
  set(QJS_BUILD_EXAMPLES OFF CACHE BOOL "No examples" FORCE)
  add_subdirectory("${MOON_QUICKJS_SOURCE}" deps/quickjs EXCLUDE_FROM_ALL)
  set(MOON_TOOL_NORMALIZER "${CMAKE_CURRENT_BINARY_DIR}/legacy-tool-settings-normalizer.js")
  set(MOON_TOOL_ORACLE "${CMAKE_CURRENT_BINARY_DIR}/legacy-tool-settings-oracle.json")
  add_custom_target(native-tool-preference-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" --experimental-vm-modules "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-tool-preference-data.cjs" "${MOON_TOOL_NORMALIZER}" "${MOON_TOOL_ORACLE}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/migration"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_TOOL_NORMALIZER}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/migration/tool-settings-normalizer.js"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_TOOL_NORMALIZER}.sources.json" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/migration/tool-settings-normalizer.sources.json"
    BYPRODUCTS "${MOON_TOOL_NORMALIZER}" "${MOON_TOOL_ORACLE}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-tool-preference-data.cjs" VERBATIM)
  add_executable(legacy-tool-normalizer-tests tests/legacy_tool_normalizer_test.cpp src/legacy_tool_normalizer.cpp src/native_tool_import.cpp)
  target_include_directories(legacy-tool-normalizer-tests PRIVATE src)
  target_link_libraries(legacy-tool-normalizer-tests PRIVATE qjs moon-winrt-platform windowsapp)
  add_dependencies(legacy-tool-normalizer-tests native-tool-preference-resource)
  add_dependencies(legacy-preference-import-tests native-tool-preference-resource)
  add_dependencies(legacy-browser-storage-tests native-tool-preference-resource)
  target_link_libraries(legacy-preference-import-tests PRIVATE qjs)
  target_link_libraries(legacy-browser-storage-tests PRIVATE qjs)
  target_sources(moonsprite-native PRIVATE src/native_tool_import.cpp src/legacy_tool_normalizer.cpp)
  target_link_libraries(moonsprite-native PRIVATE qjs)
  add_dependencies(moonsprite-native native-tool-preference-resource)
  add_test(NAME legacy-tool-normalizer COMMAND legacy-tool-normalizer-tests "${MOON_TOOL_NORMALIZER}" "${MOON_TOOL_ORACLE}")

  if(NOT MOON_NODE_EXECUTABLE)
    message(FATAL_ERROR "Node is required to derive the native built-in palette catalog from legacy")
  endif()
  set(MOON_SEARCH_DATA "${CMAKE_CURRENT_BINARY_DIR}/native-preference-search-resources/preference-search.json")
  add_custom_target(native-preference-search-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-preference-search-data.cjs"
      "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src" "${MOON_SEARCH_DATA}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_SEARCH_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/preference-search.json"
    BYPRODUCTS "${MOON_SEARCH_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-preference-search-data.cjs" VERBATIM)
  add_dependencies(moonsprite-native native-preference-search-resource)
  set(MOON_MENU_LANGUAGE_DATA "${CMAKE_CURRENT_BINARY_DIR}/generated/menu-language.json")
  add_custom_target(native-menu-language-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-menu-language-data.cjs" "${MOON_MENU_LANGUAGE_DATA}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_MENU_LANGUAGE_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/menu-language.json"
    BYPRODUCTS "${MOON_MENU_LANGUAGE_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-menu-language-data.cjs" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/native-palette-copy.cjs" VERBATIM)
  add_dependencies(moonsprite-native native-menu-language-resource)
  set(MOON_SHORTCUT_LANGUAGE_DATA "${CMAKE_CURRENT_BINARY_DIR}/generated/shortcut-language.json")
  add_custom_target(native-shortcut-language-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-shortcut-language-data.cjs" "${MOON_SHORTCUT_LANGUAGE_DATA}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_SHORTCUT_LANGUAGE_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/shortcut-language.json"
    BYPRODUCTS "${MOON_SHORTCUT_LANGUAGE_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-shortcut-language-data.cjs" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/native-palette-copy.cjs" VERBATIM)
  add_dependencies(moonsprite-native native-shortcut-language-resource)
  set(MOON_PREFERENCES_LANGUAGE_DATA "${CMAKE_CURRENT_BINARY_DIR}/generated/preferences-language.json")
  add_custom_target(native-preferences-language-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-preferences-language-data.cjs" "${MOON_PREFERENCES_LANGUAGE_DATA}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_PREFERENCES_LANGUAGE_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/preferences-language.json"
    BYPRODUCTS "${MOON_PREFERENCES_LANGUAGE_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-preferences-language-data.cjs" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/native-palette-copy.cjs" VERBATIM)
  add_dependencies(moonsprite-native native-preferences-language-resource)
  set(MOON_COMPONENT_DATA "${CMAKE_CURRENT_BINARY_DIR}/generated/component-library.json")
  add_custom_target(native-component-library-resource
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-component-library-data.cjs"
      "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/components/ComponentLibrary.tsx" "${MOON_COMPONENT_DATA}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_COMPONENT_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/component-library.json"
    BYPRODUCTS "${MOON_COMPONENT_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-component-library-data.cjs" VERBATIM)
  add_dependencies(moonsprite-native native-component-library-resource)

  set(MOON_THEME_DATA "${CMAKE_CURRENT_BINARY_DIR}/native-theme-resources/builtin-themes.json")
  add_custom_command(OUTPUT "${MOON_THEME_DATA}"
    COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-runtime-theme-data.cjs"
      "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/core/theme.ts" "${MOON_THEME_DATA}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-runtime-theme-data.cjs"
      "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src/renderer/src/core/theme.ts" VERBATIM)
  add_custom_target(native-theme-resource
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/themes"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_THEME_DATA}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/themes/builtin-themes.json"
    DEPENDS "${MOON_THEME_DATA}" VERBATIM)
  if(TARGET moonsprite-native)
    add_dependencies(moonsprite-native native-theme-resource)
  endif()
  add_dependencies(legacy-preference-import-tests native-theme-resource)
  add_dependencies(legacy-browser-storage-tests native-theme-resource)
  set(MOON_HELLO_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/legacy/docs/extensions/examples/hello-runtime")
  set(MOON_HELLO_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/native-example-resources/hello-runtime")
  add_custom_command(OUTPUT "${MOON_HELLO_OUTPUT}/manifest.json" "${MOON_HELLO_OUTPUT}/runtime.html" "${MOON_HELLO_OUTPUT}/window.html"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/port-hello-runtime.py"
      --source "${MOON_HELLO_SOURCE}" --output "${MOON_HELLO_OUTPUT}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/port-hello-runtime.py"
      "${MOON_HELLO_SOURCE}/manifest.json" "${MOON_HELLO_SOURCE}/runtime.html" "${MOON_HELLO_SOURCE}/window.html"
    VERBATIM)
  add_custom_target(native-hello-runtime-resource
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/examples/hello-runtime"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${MOON_HELLO_OUTPUT}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/examples/hello-runtime"
    DEPENDS "${MOON_HELLO_OUTPUT}/manifest.json" "${MOON_HELLO_OUTPUT}/runtime.html" "${MOON_HELLO_OUTPUT}/window.html" VERBATIM)
  if(TARGET moonsprite-native)
    add_dependencies(moonsprite-native native-hello-runtime-resource)
  endif()
  set(MOON_NATIVE_PET_PACKAGE "${CMAKE_CURRENT_BINARY_DIR}/native-builtin-resources/pet-companion.msext")
  add_custom_command(OUTPUT "${MOON_NATIVE_PET_PACKAGE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/port-pet-companion.py"
      --source "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/bundled-extensions/pet-companion.msext"
      --output "${MOON_NATIVE_PET_PACKAGE}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/port-pet-companion.py"
      "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/bundled-extensions/pet-companion.msext"
    VERBATIM)
  add_custom_target(native-pet-resource
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/bundled-extensions"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MOON_NATIVE_PET_PACKAGE}" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/assets/bundled-extensions/pet-companion.msext"
    DEPENDS "${MOON_NATIVE_PET_PACKAGE}" VERBATIM)
  if(TARGET moonsprite-native)
    add_dependencies(moonsprite-native native-pet-resource)
  endif()
  add_library(moon-extension-image-codec src/extension_form_image.cpp)
  target_include_directories(moon-extension-image-codec PUBLIC src "${PATTERN_SKIA_ROOT}")
  target_link_libraries(moon-extension-image-codec PRIVATE windowsapp "${PATTERN_SKIA_ROOT}/out/Release-x64/skia.lib" opengl32 fontsub user32 gdi32)
  add_library(moon-extension-js src/extension_js_engine.cpp src/extension_assets.cpp src/extension_media.cpp)
  target_include_directories(moon-extension-js PUBLIC src)
  target_include_directories(moon-extension-js PRIVATE "${PATTERN_SKIA_ROOT}")
  target_link_libraries(moon-extension-js PRIVATE qjs winsqlite3 moon-extension-image-codec windowsapp)
  add_executable(extension-js-tests tests/extension_js_test.cpp src/extension_storage.cpp)
  target_link_libraries(extension-js-tests PRIVATE moon-extension-js moon-project-reader windowsapp)
  add_test(NAME extension-js COMMAND extension-js-tests)
  add_test(NAME extension-service-transport COMMAND extension-js-tests --services-only)
  add_test(NAME extension-control-transport COMMAND extension-js-tests --controls-only)
  add_test(NAME extension-runtime-lifecycle COMMAND extension-js-tests --lifecycle-only)
  add_executable(extension-system-clipboard-tests tests/extension_system_clipboard_test.cpp src/extension_storage.cpp)
  target_include_directories(extension-system-clipboard-tests PRIVATE "${DEPS}/laf")
  target_link_libraries(extension-system-clipboard-tests PRIVATE moon-extension-js moon-project-reader clip windowsapp user32)
  add_test(NAME extension-system-clipboard COMMAND extension-system-clipboard-tests "${CMAKE_CURRENT_BINARY_DIR}/extension-system-clipboard-test-owned")
  add_test(NAME extension-clipboard-adapter COMMAND extension-system-clipboard-tests --adapter-only)
  set_tests_properties(extension-system-clipboard PROPERTIES TIMEOUT 30 SKIP_RETURN_CODE 77)
  add_executable(extension-media-tests tests/extension_media_test.cpp src/extension_storage.cpp)
  target_link_libraries(extension-media-tests PRIVATE moon-extension-js moon-project-reader windowsapp)
  add_test(NAME extension-media COMMAND extension-media-tests "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/pets/mooncat.mspet")
  add_executable(pet-companion-native-tests tests/pet_companion_native_test.cpp src/extension_storage.cpp)
  target_link_libraries(pet-companion-native-tests PRIVATE moon-extension-js moon-project-reader windowsapp)
  add_dependencies(pet-companion-native-tests native-pet-resource)
  add_test(NAME pet-companion-native COMMAND pet-companion-native-tests "${MOON_NATIVE_PET_PACKAGE}" "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/pets/mooncat.mspet")
  add_executable(pet-sprite-runtime-tests tests/pet_sprite_runtime_test.cpp src/extension_storage.cpp)
  target_link_libraries(pet-sprite-runtime-tests PRIVATE moon-extension-js moon-project-reader windowsapp)
  add_dependencies(pet-sprite-runtime-tests native-pet-resource)
  add_test(NAME pet-sprite-runtime COMMAND pet-sprite-runtime-tests "${MOON_NATIVE_PET_PACKAGE}" "${CMAKE_CURRENT_SOURCE_DIR}/legacy/src-tauri/resources/pets/mooncat.mspet")
  if(TARGET moonsprite-native)
    target_link_libraries(moonsprite-native PRIVATE moon-extension-js)
  endif()
endif()

if(TARGET qjs)
  set_property(SOURCE src/project_information_format.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${MOON_QUICKJS_SOURCE}")
  add_executable(project-information-format-tests tests/project_information_format_test.cpp src/project_information_format.cpp)
  target_include_directories(project-information-format-tests PRIVATE src)
  target_link_libraries(project-information-format-tests PRIVATE qjs windowsapp)
  add_test(NAME project-information-format COMMAND "${MOON_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify-project-information-format.cjs" "$<TARGET_FILE:project-information-format-tests>")
endif()


add_executable(tool-brush-profiles-tests tests/tool_brush_profiles_test.cpp)
target_include_directories(tool-brush-profiles-tests PRIVATE src)
add_test(NAME tool-brush-profiles COMMAND tool-brush-profiles-tests)

if(TARGET moonsprite-native)
  target_sources(moonsprite-native PRIVATE src/editor_tool_brush_profiles.cpp)
endif()

# Development throughput without changing Release optimization or output paths.
# One shared editor declaration graph is parsed once, not once per editor TU.
option(MOONSPRITE_EDITOR_PCH "Precompile the shared native editor headers" ON)
set(MOONSPRITE_COMPILE_JOBS "2" CACHE STRING "Maximum concurrent compiler processes per native app target")
if(TARGET moonsprite-native AND MSVC)
  if(NOT MOONSPRITE_COMPILE_JOBS MATCHES "^[1-4]$")
    message(FATAL_ERROR "MOONSPRITE_COMPILE_JOBS must be between 1 and 4")
  endif()
  target_compile_options(moonsprite-native PRIVATE "/MP${MOONSPRITE_COMPILE_JOBS}")
  foreach(MOON_HEADER_CHECK IN ITEMS core-public-headers-tests ui-public-headers-tests)
    if(TARGET ${MOON_HEADER_CHECK})
      # Header self-containment tests deliberately do not share a PCH.
      target_compile_options(${MOON_HEADER_CHECK} PRIVATE "/MP${MOONSPRITE_COMPILE_JOBS}")
    endif()
  endforeach()
  if(MOONSPRITE_EDITOR_PCH)
    target_precompile_headers(moonsprite-native PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:<editor.h>>")
    get_target_property(MOON_NATIVE_SOURCES moonsprite-native SOURCES)
    foreach(MOON_SOURCE IN LISTS MOON_NATIVE_SOURCES)
      if(NOT IS_ABSOLUTE "${MOON_SOURCE}")
        set(MOON_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/${MOON_SOURCE}")
      endif()
      # Standalone widgets/core adapters must retain their own include context.
      if(EXISTS "${MOON_SOURCE}" AND MOON_SOURCE MATCHES "\\.cpp$")
        file(READ "${MOON_SOURCE}" MOON_SOURCE_TEXT LIMIT 4096)
        if(NOT MOON_SOURCE_TEXT MATCHES "#include[ \t]+\"editor\\.h\"")
          set_source_files_properties("${MOON_SOURCE}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
        endif()
      endif()
    endforeach()
  endif()
endif()

add_executable(mouse-motion-history-tests tests/mouse_motion_history_test.cpp)
target_include_directories(mouse-motion-history-tests PRIVATE src)
if(WIN32)
  target_link_libraries(mouse-motion-history-tests PRIVATE user32)
endif()
add_test(NAME mouse-motion-history COMMAND mouse-motion-history-tests)
