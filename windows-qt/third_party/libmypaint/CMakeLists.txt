add_library(compositor_mypaint STATIC
    mypaint-brush.c mypaint-brush-settings.c mypaint-mapping.c
    mypaint-surface.c mypaint-rectangle.c helpers.c rng-double.c)
target_include_directories(compositor_mypaint PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(compositor_mypaint PRIVATE json-c)
target_compile_definitions(compositor_mypaint PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
set_target_properties(compositor_mypaint PROPERTIES AUTOMOC OFF AUTORCC OFF C_STANDARD 11)

