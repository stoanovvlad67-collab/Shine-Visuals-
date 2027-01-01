cmake_minimum_required(VERSION 3.22.1)
project(visualclient LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(visualclient SHARED src/main.cpp)

find_library(LOG_LIB log)
find_library(EGL_LIB EGL)
find_library(GLES_LIB GLESv2)
find_library(ANDROID_LIB android)

target_link_libraries(visualclient
    ${LOG_LIB} ${EGL_LIB} ${GLES_LIB} ${ANDROID_LIB} dl
)

target_compile_options(visualclient PRIVATE -O2 -fvisibility=hidden -Wall -Wextra)
