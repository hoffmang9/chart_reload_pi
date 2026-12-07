cmake_minimum_required(VERSION 3.16)

project(chart_reload_pi VERSION 0.1.0 LANGUAGES CXX)
# Pre-release tag, such as "beta1"; empty for a release.
set(PLUGIN_VERSION_PRE "")
if(PLUGIN_VERSION_PRE)
  set(PLUGIN_VERSION_STRING "${PROJECT_VERSION}-${PLUGIN_VERSION_PRE}")
else()
  set(PLUGIN_VERSION_STRING "${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

configure_file(src/version.h.in version.h @ONLY)

add_library(chart_reload_pi MODULE src/chart_reload_pi.cpp)
target_include_directories(chart_reload_pi PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/api)
set_target_properties(chart_reload_pi PROPERTIES
  PREFIX "lib" CXX_VISIBILITY_PRESET hidden)

if(APPLE)
  # Build against the wxWidgets that OpenCPN.app ships (OpenCPN's macOS
  # dependency bundle, see scripts/build-macos.sh), then point the plugin at
  # the copies inside the app, which OpenCPN has already loaded.
  set(WX_PREFIX "" CACHE PATH "OpenCPN macOS dependency bundle")
  if(NOT EXISTS "${WX_PREFIX}/include/wx-3.2/wx/wx.h")
    message(FATAL_ERROR "Set WX_PREFIX to OpenCPN's macOS dependency bundle")
  endif()
  target_include_directories(chart_reload_pi SYSTEM PRIVATE
    "${WX_PREFIX}/lib/wx/include/osx_cocoa-unicode-3.2"
    "${WX_PREFIX}/include/wx-3.2")
  target_compile_definitions(chart_reload_pi PRIVATE
    # As wx-config in the bundle: its wxWidgets is built with wxDEBUG_LEVEL=0.
    __WXOSX_COCOA__ __WXOSX__ __WXMAC__ WXUSINGDLL wxDEBUG_LEVEL=0
    _FILE_OFFSET_BITS=64)
  set(WX_LIBS baseu osx_cocoau_core)
  foreach(lib ${WX_LIBS})
    target_link_libraries(chart_reload_pi PRIVATE
      "${WX_PREFIX}/lib/libwx_${lib}-3.2.dylib")
  endforeach()
  # OpenCPN's plugin API is resolved in the running OpenCPN.
  target_link_options(chart_reload_pi PRIVATE -undefined dynamic_lookup)
  set_target_properties(chart_reload_pi PROPERTIES SUFFIX ".dylib")
  foreach(lib ${WX_LIBS})
    add_custom_command(TARGET chart_reload_pi POST_BUILD
      COMMAND install_name_tool -change
        "/usr/local/lib/libwx_${lib}-3.2.dylib"
        "@executable_path/../Frameworks/libwx_${lib}-3.2.dylib"
        "$<TARGET_FILE:chart_reload_pi>")
  endforeach()
  add_custom_command(TARGET chart_reload_pi POST_BUILD
    COMMAND codesign --force --sign - "$<TARGET_FILE:chart_reload_pi>")
else()
  find_package(wxWidgets 3.2 REQUIRED COMPONENTS core base)
  include(${wxWidgets_USE_FILE})
  target_link_libraries(chart_reload_pi PRIVATE ${wxWidgets_LIBRARIES})
endif()
