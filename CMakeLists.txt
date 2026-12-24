cmake_minimum_required(VERSION 3.25)
set(QT_NO_PRIVATE_MODULE_WARNING ON)
project(Cutora VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui GuiPrivate ShaderTools)
qt_standard_project_setup(REQUIRES 6.8)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> $<$<COMPILE_LANGUAGE:CXX>:-Wno-missing-field-initializers>)

add_library(cutora_model STATIC
  engine/model/timebase.h engine/model/project.h engine/model/project.cpp
  engine/edit/operations.h engine/edit/operations.cpp engine/edit/editor.h engine/edit/editor.cpp
  engine/edit/subtitles.h engine/edit/subtitles.cpp)
target_include_directories(cutora_model PUBLIC engine)
target_link_libraries(cutora_model PUBLIC Qt6::Core)

# FFmpeg (LGPL shared build, see tools/setup_windows.py)
set(FFMPEG_DIR "$ENV{CUTORA_FFMPEG}" CACHE PATH "Folder with FFmpeg's include, lib and bin")
add_library(ffmpeg INTERFACE)
target_include_directories(ffmpeg SYSTEM INTERFACE ${FFMPEG_DIR}/include)
foreach(l avformat avcodec swscale swresample avutil)
  find_library(FF_${l} NAMES ${l} PATHS ${FFMPEG_DIR}/lib REQUIRED NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
  target_link_libraries(ffmpeg INTERFACE ${FF_${l}})
endforeach()
if(IOS) # FFmpeg is linked in statically there (tools/build_ffmpeg_ios.sh), with what it uses from the system
  target_link_libraries(ffmpeg INTERFACE z bz2 iconv "-framework VideoToolbox" "-framework CoreMedia" "-framework CoreVideo"
                        "-framework AudioToolbox" "-framework CoreFoundation" "-framework CoreServices" "-framework Security")
endif()

add_library(miniaudio STATIC third_party/miniaudio/miniaudio.c)
if(IOS) # miniaudio talks to AVAudioSession there, which is Objective-C
  set_source_files_properties(third_party/miniaudio/miniaudio.c PROPERTIES COMPILE_OPTIONS "-xobjective-c")
  target_link_libraries(miniaudio PUBLIC "-framework AVFoundation" "-framework AudioToolbox" "-framework Foundation")
endif()

add_library(cutora_engine STATIC
  engine/media/ffmpeg.h engine/media/worker.h engine/media/picture.h engine/media/probe.h engine/media/probe.cpp
  engine/media/videoreader.h engine/media/videoreader.cpp engine/media/pcmreader.h engine/media/pcmreader.cpp
  engine/media/cache.h engine/media/cache.cpp engine/media/proxy.h engine/media/proxy.cpp
  engine/analysis/flow.h engine/analysis/flow.cpp engine/analysis/motion.h engine/analysis/motion.cpp
  engine/analysis/sounds.h engine/analysis/sounds.cpp engine/edit/smart.h engine/edit/smart.cpp
  engine/render/effects.h engine/render/effects.cpp engine/render/animation.h engine/render/animation.cpp
  engine/render/textrender.h engine/render/textrender.cpp engine/render/scene.h engine/render/scene.cpp
  engine/render/compositor.h engine/render/compositor.cpp
  engine/render/player.h engine/render/player.cpp
  engine/audio/dsp.h engine/audio/dsp.cpp engine/audio/mixer.h engine/audio/mixer.cpp
  engine/audio/device.h engine/audio/device.cpp
  engine/export/exporter.h engine/export/exporter.cpp)
target_link_libraries(cutora_engine PUBLIC cutora_model Qt6::Gui Qt6::GuiPrivate ffmpeg PRIVATE miniaudio)

# Every file in effects/shaders is picked up automatically; see docs/EFFECTS.md.
file(GLOB CORE_SHADERS CONFIGURE_DEPENDS engine/render/shaders/*.vert engine/render/shaders/*.frag)
file(GLOB FX_SHADERS CONFIGURE_DEPENDS effects/shaders/*.frag)
set(SHADER_LANGS GLSL "300 es,330" HLSL 50 MSL 20)
qt_add_shaders(cutora_engine core_shaders PREFIX /cutora/shaders BASE engine/render/shaders ${SHADER_LANGS} FILES ${CORE_SHADERS})
qt_add_shaders(cutora_engine fx_shaders PREFIX /cutora/shaders BASE effects/shaders ${SHADER_LANGS} FILES ${FX_SHADERS})
qt_add_resources(cutora_engine effect_data PREFIX /cutora BASE effects FILES effects/effects.json)
file(GLOB FONTS CONFIGURE_DEPENDS assets/fonts/*.ttf)
qt_add_resources(cutora_engine fonts PREFIX /cutora/fonts BASE assets/fonts FILES ${FONTS})
target_precompile_headers(cutora_engine PRIVATE <QtGui> <vector> <memory> <algorithm>)

add_subdirectory(app)

if(NOT ANDROID AND NOT IOS) # a phone gets only the app
  add_executable(cutora-cli cli/main.cpp)
  target_link_libraries(cutora-cli PRIVATE cutora_engine)
  enable_testing()
  add_subdirectory(tests)
endif()
