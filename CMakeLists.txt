cmake_minimum_required(VERSION 3.16)

project(chart_reload_pi VERSION 0.1.1 LANGUAGES CXX)
# Pre-release tag, such as "beta1"; empty for a release.
set(PLUGIN_VERSION_PRE "")
if(PLUGIN_VERSION_PRE)
  set(PLUGIN_VERSION_STRING "${PROJECT_VERSION}-${PLUGIN_VERSION_PRE}")
else()
  set(PLUGIN_VERSION_STRING "${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# Off builds only the logic and its tests, which need neither wxWidgets nor
# OpenCPN (scripts/test-core.sh).
option(BUILD_PLUGIN "Build the OpenCPN plugin" ON)
if(MSVC)
  add_compile_options(/W4 /utf-8)
  if(WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
  endif()
else()
  add_compile_options(-Wall -Wextra)
  if(WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
  endif()
endif()

configure_file(src/version.h.in version.h @ONLY)

# The plugin's logic and its side of the request protocol: plain C++, no
# wxWidgets or OpenCPN, so the tests build and run anywhere (with
# -DBUILD_PLUGIN=OFF where wxWidgets or OpenCPN's import library is missing).
add_library(chart_reload_core STATIC src/reload_logic.cpp
                                     src/request_folder.cpp)
target_include_directories(chart_reload_core PUBLIC src)
set_target_properties(chart_reload_core PROPERTIES
  POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)

enable_testing()
add_executable(chart_reload_test tests/chart_reload_test.cpp)
target_link_libraries(chart_reload_test PRIVATE chart_reload_core)
add_test(NAME chart_reload_test COMMAND chart_reload_test)

if(NOT BUILD_PLUGIN)
  return()
endif()

# The plugin's icon, src/icon.svg, as a string in icon_svg.h.
file(READ src/icon.svg ICON_SVG)
configure_file(src/icon_svg.h.in icon_svg.h @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/icon.svg)
# For scripts/package.sh.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/plugin-version.txt"
  "${PLUGIN_VERSION_STRING}\n")

add_library(chart_reload_pi MODULE src/chart_reload_pi.cpp)
# The plugin's path, for scripts/build.sh: plugin-Release.txt for a Release
# build, with any generator.
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/plugin-$<CONFIG>.txt"
  CONTENT "$<TARGET_FILE:chart_reload_pi>\n")
target_include_directories(chart_reload_pi PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
# OpenCPN's plugin API header, as released: not ours to warn about.
target_include_directories(chart_reload_pi SYSTEM PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/api)
target_link_libraries(chart_reload_pi PRIVATE chart_reload_core)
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

if(WIN32)
  # Plugins link OpenCPN's API through an import library from
  # OpenCPN/opencpn-libs: api-18/msvc-wx32/opencpn.lib for 32-bit OpenCPN
  # (5.14 and earlier), api-18/msvc-wx33-x64/opencpn.lib for 64-bit (5.15+).
  set(OPENCPN_LIB "" CACHE FILEPATH "OpenCPN's opencpn.lib import library")
  if(NOT EXISTS "${OPENCPN_LIB}")
    message(FATAL_ERROR "Set OPENCPN_LIB to OpenCPN's opencpn.lib")
  endif()
  target_link_libraries(chart_reload_pi PRIVATE "${OPENCPN_LIB}")
  target_compile_definitions(chart_reload_pi PRIVATE UNICODE _UNICODE)
  # OpenCPN loads chart_reload_pi.dll; elsewhere, libchart_reload_pi.*
  set_target_properties(chart_reload_pi PROPERTIES PREFIX "")
endif()
