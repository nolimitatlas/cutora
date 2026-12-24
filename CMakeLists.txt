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

enable_testing()
add_subdirectory(tests)
