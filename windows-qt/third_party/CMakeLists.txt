include(skia-native.cmake)
set(NATIVE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../.tools/sources")
set(LCMS_ROOT "${NATIVE_SOURCES}/lcms2-2.19.1")
set(ZLIB_ROOT "${NATIVE_SOURCES}/zlib-1.3.2")
if(NOT EXISTS "${LCMS_ROOT}/include/lcms2.h" OR NOT EXISTS "${ZLIB_ROOT}/zlib.h")
    message(FATAL_ERROR "Run python windows-qt/scripts/prepare-native-deps.py before configuring.")
endif()
file(GLOB LCMS_CORE CONFIGURE_DEPENDS "${LCMS_ROOT}/src/*.c")
add_library(compositor_lcms STATIC ${LCMS_CORE})
target_include_directories(compositor_lcms PUBLIC "${LCMS_ROOT}/include")
target_compile_definitions(compositor_lcms PRIVATE _CRT_SECURE_NO_WARNINGS)
add_library(compositor_zlib STATIC
    "${ZLIB_ROOT}/adler32.c" "${ZLIB_ROOT}/compress.c" "${ZLIB_ROOT}/crc32.c"
    "${ZLIB_ROOT}/deflate.c" "${ZLIB_ROOT}/infback.c" "${ZLIB_ROOT}/inffast.c"
    "${ZLIB_ROOT}/inflate.c" "${ZLIB_ROOT}/inftrees.c" "${ZLIB_ROOT}/trees.c"
    "${ZLIB_ROOT}/uncompr.c" "${ZLIB_ROOT}/zutil.c")
target_include_directories(compositor_zlib PUBLIC "${ZLIB_ROOT}")
target_compile_definitions(compositor_zlib PRIVATE _CRT_SECURE_NO_WARNINGS)

# Brush runtime: vendored ISC engine and MIT JSON parser; no downloads at configure time.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(BUILD_APPS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(DISABLE_WERROR ON CACHE BOOL "" FORCE)
add_subdirectory(json-c EXCLUDE_FROM_ALL)
add_subdirectory(libmypaint)
