cmake_minimum_required(VERSION 3.25)
project(Cutora VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui)
qt_standard_project_setup(REQUIRES 6.8)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> $<$<COMPILE_LANGUAGE:CXX>:-Wno-missing-field-initializers>)

add_library(cutora_model STATIC
  engine/model/timebase.h engine/model/project.h engine/model/project.cpp
  engine/edit/operations.h engine/edit/operations.cpp engine/edit/editor.h engine/edit/editor.cpp)
target_include_directories(cutora_model PUBLIC engine)
target_link_libraries(cutora_model PUBLIC Qt6::Core)

# FFmpeg (LGPL shared build, see tools/setup_windows.py)
set(FFMPEG_DIR "$ENV{CUTORA_FFMPEG}" CACHE PATH "Folder with FFmpeg's include, lib and bin")
add_library(ffmpeg INTERFACE)
target_include_directories(ffmpeg SYSTEM INTERFACE ${FFMPEG_DIR}/include)
foreach(l avformat avcodec swscale swresample avutil)
  find_library(FF_${l} NAMES ${l} PATHS ${FFMPEG_DIR}/lib REQUIRED NO_DEFAULT_PATH)
  target_link_libraries(ffmpeg INTERFACE ${FF_${l}})
endforeach()

add_library(cutora_engine STATIC
  engine/media/ffmpeg.h engine/media/picture.h engine/media/probe.h engine/media/probe.cpp
  engine/media/videoreader.h engine/media/videoreader.cpp engine/media/pcmreader.h engine/media/pcmreader.cpp
  engine/media/cache.h engine/media/cache.cpp)
target_link_libraries(cutora_engine PUBLIC cutora_model Qt6::Gui ffmpeg)
target_precompile_headers(cutora_engine PRIVATE <QtGui> <vector> <memory> <algorithm>)

enable_testing()
add_subdirectory(tests)
