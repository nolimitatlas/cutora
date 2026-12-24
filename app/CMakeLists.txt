find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Qml Network)

file(GLOB QML RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml qml/controls/*.qml qml/*.js)
foreach(f ${QML})
  get_filename_component(n ${f} NAME)
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS qml/${n})
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Compiling the interface ahead of time makes it start faster but building slower.
option(CUTORA_RELEASE "Build for distribution" OFF)
if(NOT CUTORA_RELEASE)
  set(NO_AOT NO_CACHEGEN)
endif()

qt_add_library(cutora_app STATIC)
qt_add_qml_module(cutora_app URI Cutora VERSION 1.0
  SOURCES studio.h studio.cpp models.h models.cpp views.h views.cpp appcontroller.h appcontroller.cpp
          exportcontroller.h exportcontroller.cpp recorder.h recorder.cpp proxies.h proxies.cpp updates.h updates.cpp smart.h smart.cpp samples.h samples.cpp startup.h startup.cpp
  QML_FILES ${QML}
  ${NO_AOT}
  DEPENDENCIES QtQuick)
target_include_directories(cutora_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cutora_app PUBLIC cutora_engine Qt6::Quick Qt6::QuickControls2 Qt6::Qml Qt6::Network)
target_precompile_headers(cutora_app PRIVATE <QtQuick> <QtGui> <memory> <vector> <algorithm>)
# Where released versions are announced: a file of our own or a GitHub address like
# https://api.github.com/repos/OWNER/NAME/releases/latest. Empty: no update check.
set(CUTORA_UPDATE_URL "" CACHE STRING "Address that describes the newest release (https)")
target_compile_definitions(cutora_app PUBLIC CUTORA_VERSION="${PROJECT_VERSION}" PRIVATE CUTORA_UPDATE_URL="${CUTORA_UPDATE_URL}")
qt_add_resources(cutora_app app_icons PREFIX /cutora/assets BASE ${PROJECT_SOURCE_DIR}/assets/icons FILES ${PROJECT_SOURCE_DIR}/assets/icons/icons.ttf)

qt_add_executable(cutora WIN32 main.cpp)
target_link_libraries(cutora PRIVATE cutora_app cutora_appplugin)
