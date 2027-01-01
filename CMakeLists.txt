cmake_minimum_required(VERSION 3.22.1)
project(visualclient LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
set(HOOK_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/And64InlineHook)

add_library(visualclient SHARED
    src/main.cpp
    ${HOOK_DIR}/And64InlineHook.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(visualclient PRIVATE
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${HOOK_DIR}
)

target_compile_definitions(visualclient PRIVATE
    IMGUI_IMPL_OPENGL_ES3
)

find_library(LOG_LIB log)
find_library(EGL_LIB EGL)
find_library(GLES3_LIB GLESv3)
find_library(ANDROID_LIB android)

target_link_libraries(visualclient
    ${LOG_LIB} ${EGL_LIB} ${GLES3_LIB} ${ANDROID_LIB} dl
)

target_compile_options(visualclient PRIVATE
    -O2
    -fvisibility=hidden
    -Wno-deprecated-declarations
)
