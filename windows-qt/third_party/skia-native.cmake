set(SKIA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.tools/skia-native-4.153.1")
if(NOT MSVC OR NOT EXISTS "${SKIA_ROOT}/libSkiaSharp.dll")
    message(FATAL_ERROR "Run python windows-qt/scripts/prepare-skia.py; the pinned native runtime requires Windows x64/MSVC.")
endif()
file(SHA256 "${SKIA_ROOT}/libSkiaSharp.dll" SKIA_RUNTIME_HASH)
if(NOT SKIA_RUNTIME_HASH STREQUAL "935ef4a00462e6b0c4dadb870f734fa43679b4f561287fe0d28cbe2ba147e832")
    message(FATAL_ERROR "Native Skia runtime checksum mismatch.")
endif()
set(SKIA_EXPORTS sk_surface_new_raster_direct sk_surface_get_canvas sk_surface_unref
    sk_canvas_set_matrix sk_canvas_clip_rect_with_operation sk_canvas_draw_image_rect
    sk_image_new_raster_copy sk_image_unref sk_paint_new sk_paint_set_antialias sk_paint_delete)
string(JOIN "\n" SKIA_EXPORT_LINES ${SKIA_EXPORTS})
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/skia.def" "LIBRARY libSkiaSharp.dll\nEXPORTS\n${SKIA_EXPORT_LINES}\n")
execute_process(COMMAND "${CMAKE_AR}" /NOLOGO /MACHINE:X64
    "/DEF:${CMAKE_CURRENT_BINARY_DIR}/skia.def" "/OUT:${CMAKE_CURRENT_BINARY_DIR}/skia.lib"
    RESULT_VARIABLE SKIA_IMPORT_RESULT OUTPUT_QUIET)
if(NOT SKIA_IMPORT_RESULT EQUAL 0)
    message(FATAL_ERROR "Cannot generate native Skia import library.")
endif()
add_library(compositor_skia SHARED IMPORTED GLOBAL)
set_target_properties(compositor_skia PROPERTIES
    IMPORTED_LOCATION "${SKIA_ROOT}/libSkiaSharp.dll"
    IMPORTED_IMPLIB "${CMAKE_CURRENT_BINARY_DIR}/skia.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${SKIA_ROOT}"
    INTERFACE_COMPILE_DEFINITIONS SKIA_C_DLL)
