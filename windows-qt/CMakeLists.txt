cmake_minimum_required(VERSION 3.24)
project(CompositorNative VERSION 0.27.1 LANGUAGES C CXX)
configure_file(src/app/version.h.in generated/version.h @ONLY)
configure_file(src/app/version.rc.in generated/version.rc @ONLY)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 6.11 REQUIRED COMPONENTS Core Gui Widgets Test Concurrent Network OpenGLWidgets Svg JpegPrivate BundledLibjpeg PngPrivate BundledLibpng)
qt_standard_project_setup()
add_subdirectory(third_party)
set(ADS_VERSION 4.4.1)
set(BUILD_STATIC OFF CACHE BOOL "Build docking as replaceable shared library" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "No docking examples" FORCE)
add_subdirectory(third_party/qtads)
set_target_properties(qtadvanceddocking-qt6 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_library(compositor_core
    src/raster/tiled-image.cpp
    src/raster/brush-stroke.cpp
    src/raster/tone-brush.cpp
    src/raster/liquify.cpp
    src/raster/spot-heal.cpp
    src/raster/artistic-stroke.cpp
    src/raster/brush-profile.cpp
    src/brushes/brushes.qrc
    src/raster/deformation.cpp
    src/raster/selection.cpp
    src/raster/paint-result.cpp
    src/raster/resample.cpp
    src/domain/document.cpp
    src/domain/layer-defaults.cpp
    src/domain/ai-commands.cpp
    src/domain/layer-commands.cpp
    src/domain/layer-flatten.cpp
    src/domain/pixel-commands.cpp
    src/domain/quick-adjust.cpp
    src/domain/document-geometry.cpp
    src/domain/image-resize.cpp
    src/domain/guides.cpp
    src/domain/snapping.cpp
    src/domain/artboards.cpp
    src/domain/shapes.cpp
    src/domain/free-transform.cpp
    src/domain/affine.cpp
    src/domain/curves.cpp
    src/domain/schema.cpp
    src/domain/color-profile.cpp
    src/domain/color-values.cpp
    src/persistence/project-store.cpp
    src/persistence/project-cache.cpp
    src/persistence/recovery-store.cpp
    src/jobs/scheduler.cpp
    src/platform/cloud-ai.cpp
    src/domain/cloud-ai-commands.cpp
    src/platform/ai-process.cpp
    src/platform/ai-installation.cpp
    src/platform/runtime-diagnostics.cpp
    src/automation/service.cpp
    src/automation/pipe.cpp
    src/render/compositor.cpp
    src/render/color-sampler.cpp
    src/render/paged-compositor.cpp
    src/render/render-budget.cpp
    src/render/viewport-render.cpp
    src/render/filters.cpp
    src/render/filtered-raster.cpp
    src/render/adaptive-upscale.cpp
    src/render/beauty.cpp
    src/render/fills.cpp
    src/render/effects.cpp
    src/render/effect-blend.cpp
    src/render/canvas-blur.cpp
    src/render/text-layout.cpp
    src/render/studio-path.cpp
    src/render/gpu-compositor.cpp
    src/interop/brush-import.cpp
    src/interop/png-stream.cpp
    src/interop/png-reader.cpp
    src/interop/png-decoder.c
    src/interop/jpeg-encoder.c
    src/interop/jpeg-stream.cpp
    src/interop/image-export.cpp
    src/interop/image-import.cpp
    src/interop/psd-binary.cpp
    src/interop/psd-metadata.cpp
    src/interop/psd-effects.cpp
    src/interop/psd-adjustments.cpp
    src/interop/psd-store.cpp
    src/interop/smart-object.cpp
    src/interop/smart-warp.cpp
    src/interop/psd-patterns.cpp
)
target_include_directories(compositor_core PUBLIC src)
target_link_libraries(compositor_core PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::OpenGL Qt6::Network)
target_link_libraries(compositor_core PRIVATE compositor_mypaint compositor_lcms compositor_zlib compositor_skia Qt6::JpegPrivate Qt6::BundledLibjpeg Qt6::PngPrivate Qt6::BundledLibpng)
if(WIN32)
    target_link_libraries(compositor_core PRIVATE advapi32 bcrypt)
endif()
target_compile_definitions(compositor_core PUBLIC QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII)
if(MSVC)
    target_compile_options(compositor_core PUBLIC /utf-8 /W4 /permissive-)
endif()
add_library(compositor_ui STATIC
    src/ui/brush-library.cpp
    src/ui/brush-studio.cpp
    src/ui/pressure-feedback.cpp
    src/ui/pressure-devices.cpp
    src/ui/editor-theme.cpp
    src/ui/workspace-welcome.cpp
    src/ui/reference-workspace.cpp
    src/ui/editor-icons.qrc
    src/ui/editor-icons.cpp
    src/ui/workspace-compatibility.cpp
    src/ui/main-window.cpp
    src/ui/smart-object-actions.cpp
    src/ui/curve-operation-dialog.cpp
    src/ui/cloud-ai-panel.cpp
    src/ui/ai-service-settings.cpp
    src/ui/ai-dialog.cpp
    src/ui/beauty-dialog.cpp
    src/ui/preferences-dialog.cpp
    src/ui/cache-manager.cpp
    src/ui/production.cpp
    src/ui/studio.cpp
    src/ui/studio-update.cpp
    src/ui/studio-language.cpp
    src/ui/studio-design.cpp
    src/ui/studio-vectors.cpp
    src/ui/studio-automation.cpp
    src/ui/print-delivery.cpp
    src/ui/ai-queue.cpp
    src/ui/new-document-dialog.cpp
    src/ui/canvas-view.cpp
    src/ui/color-sampling.cpp
    src/ui/artboard-view.cpp
    src/ui/retouch-view.cpp
    src/ui/selection-view.cpp
    src/ui/deformation-view.cpp
    src/ui/transform-view.cpp
    src/ui/shape-view.cpp
    src/ui/adjustment-panel.cpp
    src/ui/histogram-panel.cpp
    src/ui/navigator-panel.cpp
    src/ui/tool-properties.cpp
    src/ui/curve-view.cpp
    src/ui/gradient-view.cpp
    src/ui/filter-dialog.cpp
    src/ui/filter-stack-dialog.cpp
    src/ui/layer-inspector.cpp
    src/ui/inspector-layout.cpp
    src/ui/dialog-layout.cpp
    src/ui/export-dialog.cpp
    src/ui/panel-workspace.cpp
    src/ui/panel-rail.cpp
    src/ui/layer-thumbnails.cpp
    src/ui/text-tool-options.cpp
    src/ui/curve-properties.cpp
    src/ui/color-picker-layout.cpp
    src/ui/color-range-dialog.cpp
    src/ui/select-mask-dialog.cpp
    src/ui/liquify-dialog.cpp
    src/ui/fill-dialog.cpp
    src/ui/geometry-dialog.cpp
    src/ui/workspace-panels.cpp
    src/ui/quick-adjust-dialog.cpp
    src/ui/curve-tool-options.cpp
    src/ui/shape-tool-options.cpp
    src/ui/parameter-layer-create.cpp
    src/ui/color-picker.cpp
)
target_link_libraries(compositor_ui PUBLIC compositor_core ads::qtadvanceddocking-qt6 Qt6::Widgets Qt6::Network Qt6::OpenGLWidgets Qt6::Svg)
if(WIN32)
    target_link_libraries(compositor_ui PRIVATE dwmapi)
endif()
qt_add_executable(compositor WIN32 src/app/main.cpp src/app/ui-benchmark.cpp)
target_link_libraries(compositor PRIVATE compositor_ui)
target_include_directories(compositor PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(WIN32)
    target_sources(compositor PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/version.rc")
endif()
if(MSVC)
    # Keep matching symbols locally for crash analysis, including Release builds.
    target_compile_options(compositor_core PRIVATE /Zi)
    target_compile_options(compositor_ui PRIVATE /Zi)
    target_compile_options(compositor PRIVATE /Zi)
    target_link_options(compositor PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF)
endif()
set_target_properties(compositor PROPERTIES OUTPUT_NAME "PrismPhotoStudio")
enable_testing()
qt_add_executable(alpha_blur_tests tests/alpha-blur-tests.cpp)
target_link_libraries(alpha_blur_tests PRIVATE compositor_core Qt6::Test)
add_test(NAME alpha_blur COMMAND alpha_blur_tests)
qt_add_executable(project_stream_tests tests/project-stream-tests.cpp)
target_link_libraries(project_stream_tests PRIVATE compositor_core Qt6::Test)
add_test(NAME project_stream COMMAND project_stream_tests)
qt_add_executable(psd_roundtrip_tests tests/psd-roundtrip-tests.cpp)
target_link_libraries(psd_roundtrip_tests PRIVATE compositor_core Qt6::Test Qt6::Gui)
add_test(NAME psd_roundtrip COMMAND psd_roundtrip_tests)
set_tests_properties(psd_roundtrip PROPERTIES RUN_SERIAL TRUE)
if(WIN32)
    set(NATIVE_TEST_PLATFORM windows)
else()
    set(NATIVE_TEST_PLATFORM offscreen)
endif()
qt_add_executable(soft_selection_tests tests/soft-selection-tests.cpp)
target_link_libraries(soft_selection_tests PRIVATE compositor_core Qt6::Test)
add_test(NAME soft_selection COMMAND soft_selection_tests)
qt_add_executable(scheduler_reentrancy_tests tests/scheduler-reentrancy-tests.cpp)
target_link_libraries(scheduler_reentrancy_tests PRIVATE compositor_core Qt6::Test)
add_test(NAME scheduler_reentrancy COMMAND scheduler_reentrancy_tests)
qt_add_executable(diagnostics_tests tests/diagnostics-tests.cpp)
target_link_libraries(diagnostics_tests PRIVATE compositor_core Qt6::Test)
add_test(NAME diagnostics COMMAND diagnostics_tests)
qt_add_executable(diagnostics_gui_tests tests/diagnostics-gui-tests.cpp)
target_link_libraries(diagnostics_gui_tests PRIVATE compositor_ui Qt6::Test)
add_test(NAME diagnostics_gui COMMAND diagnostics_gui_tests -platform ${NATIVE_TEST_PLATFORM})
qt_add_executable(core_tests tests/core-tests.cpp)
target_link_libraries(core_tests PRIVATE compositor_core Qt6::Test)
target_compile_definitions(core_tests PRIVATE COMPOSITOR_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
add_test(NAME core COMMAND core_tests)
qt_add_executable(recovery_fixture tests/recovery-fixture.cpp)
target_link_libraries(recovery_fixture PRIVATE compositor_core)
qt_add_executable(storage_fault_tests tests/storage-fault-tests.cpp)
target_link_libraries(storage_fault_tests PRIVATE compositor_core Qt6::Test)
add_dependencies(storage_fault_tests recovery_fixture)
add_test(NAME storage_fault COMMAND storage_fault_tests)
qt_add_executable(capacity_fixture tests/capacity-fixture.cpp)
target_link_libraries(capacity_fixture PRIVATE compositor_core)
qt_add_executable(capacity_lifecycle_fixture tests/capacity-lifecycle-fixture.cpp)
target_link_libraries(capacity_lifecycle_fixture PRIVATE compositor_core)
qt_add_executable(image_export_fixture tests/image-export-fixture.cpp)
target_link_libraries(image_export_fixture PRIVATE compositor_core)
qt_add_executable(mask_capacity_fixture tests/mask-capacity-fixture.cpp)
target_link_libraries(mask_capacity_fixture PRIVATE compositor_core)
qt_add_executable(quick_adjust_capacity_fixture tests/quick-adjust-capacity-fixture.cpp)
target_link_libraries(quick_adjust_capacity_fixture PRIVATE compositor_ui)
qt_add_executable(filter_capacity_fixture tests/filter-capacity-fixture.cpp)
target_link_libraries(filter_capacity_fixture PRIVATE compositor_ui)

qt_add_executable(sampling_capacity_fixture tests/sampling-capacity-fixture.cpp)
target_link_libraries(sampling_capacity_fixture PRIVATE compositor_core)
qt_add_executable(gpu_probe tests/gpu-probe.cpp)
target_link_libraries(gpu_probe PRIVATE compositor_core Qt6::OpenGL)
qt_add_executable(gpu_fixture tests/gpu-fixture.cpp)
target_link_libraries(gpu_fixture PRIVATE compositor_core Qt6::OpenGL)
qt_add_executable(gpu_gui_tests tests/gpu-gui-tests.cpp)
target_link_libraries(gpu_gui_tests PRIVATE compositor_ui Qt6::Test)
add_dependencies(core_tests recovery_fixture)
qt_add_executable(gui_tests tests/gui-tests.cpp)
target_link_libraries(gui_tests PRIVATE compositor_ui Qt6::Test)
target_compile_definitions(gui_tests PRIVATE COMPOSITOR_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
add_test(NAME gui COMMAND gui_tests -platform ${NATIVE_TEST_PLATFORM})
set_tests_properties(core gui PROPERTIES ENVIRONMENT "QT_LOGGING_RULES=qt.qpa.*=false")

qt_add_executable(ai_fixture tests/ai-fixture.cpp)
target_link_libraries(ai_fixture PRIVATE compositor_core)

add_custom_target(ai_scripts
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/ai" "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/ai"
    COMMENT "Deploying native AI worker scripts")
foreach(target compositor gui_tests ai_fixture)
    add_dependencies(${target} ai_scripts)
endforeach()

qt_add_executable(ai_gui_tests tests/ai-gui-tests.cpp)
target_link_libraries(ai_gui_tests PRIVATE compositor_ui Qt6::Test)
target_compile_definitions(ai_gui_tests PRIVATE COMPOSITOR_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
add_dependencies(ai_gui_tests ai_scripts)

qt_add_executable(lifecycle_gui_tests tests/lifecycle-gui-tests.cpp)
target_link_libraries(lifecycle_gui_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(panel_workspace_tests tests/panel-workspace-tests.cpp)
target_link_libraries(panel_workspace_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(real_psd_review tests/real-psd-review.cpp)
target_link_libraries(real_psd_review PRIVATE compositor_ui)

qt_add_executable(advanced_psd_tests tests/advanced-psd-tests.cpp)
target_link_libraries(advanced_psd_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(home_performance_tests tests/home-performance-tests.cpp)
target_link_libraries(home_performance_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(zoom_presentation_tests tests/zoom-presentation-tests.cpp)
target_link_libraries(zoom_presentation_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(curve_properties_tests tests/curve-properties-tests.cpp)
target_link_libraries(curve_properties_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(psd_open_tests tests/psd-open-tests.cpp)
target_link_libraries(psd_open_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(brush_tests tests/brush-tests.cpp)
target_link_libraries(brush_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(adjustment_panel_tests tests/adjustment-panel-tests.cpp)
target_link_libraries(adjustment_panel_tests PRIVATE compositor_ui Qt6::Test)

qt_add_executable(text_color_interaction_tests tests/text-color-interaction-tests.cpp)
target_link_libraries(text_color_interaction_tests PRIVATE compositor_ui Qt6::Test)
add_test(NAME text_color_interaction COMMAND text_color_interaction_tests -platform ${NATIVE_TEST_PLATFORM})

qt_add_executable(cloud_ai_tests tests/cloud-ai-tests.cpp)
target_link_libraries(cloud_ai_tests PRIVATE compositor_ui Qt6::Test)
add_test(NAME cloud_ai COMMAND cloud_ai_tests -platform ${NATIVE_TEST_PLATFORM})

# Every executable uses the same pinned native rasterizer, including isolated fixtures.
get_property(NATIVE_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(target IN LISTS NATIVE_TARGETS)
    get_target_property(kind ${target} TYPE)
    if(kind STREQUAL "EXECUTABLE")
        add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:compositor_skia>" "$<TARGET_FILE_DIR:${target}>/libSkiaSharp.dll")
    endif()
endforeach()

foreach(suite ai_gui panel_workspace advanced_psd home_performance zoom_presentation curve_properties psd_open brush adjustment_panel gpu_gui)
    add_test(NAME ${suite} COMMAND ${suite}_tests -platform ${NATIVE_TEST_PLATFORM})
    set_tests_properties(${suite} PROPERTIES RUN_SERIAL TRUE)
endforeach()
set_tests_properties(gui diagnostics_gui text_color_interaction cloud_ai PROPERTIES RUN_SERIAL TRUE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME lifecycle COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify-native-suite.py --configuration $<CONFIG> --suite lifecycle_gui_tests)
set_tests_properties(lifecycle PROPERTIES RUN_SERIAL TRUE TIMEOUT 2100)
