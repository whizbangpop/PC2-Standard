# SPDX-FileCopyrightText: 2026 whxpop
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.21)
project(PC2Studio VERSION 0.1.0 LANGUAGES CXX)

option(PC2_BUILD_APP "Build the PC2 Studio application (needs Qt 6.4 or later)" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
if(MSVC)
  add_compile_options(/W3 /utf-8 /permissive-)
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra)
endif()

# The compiler and editing rules. No dependencies.
add_library(pc2core STATIC
  core/edit.cpp core/pc2.cpp core/unicode.cpp core/workfile.cpp)
target_include_directories(pc2core PUBLIC core)

add_executable(pc2cc cli/pc2cc.cpp)
target_link_libraries(pc2cc PRIVATE pc2core)

enable_testing()
add_executable(core_test tests/core_test.cpp)
target_link_libraries(core_test PRIVATE pc2core)
add_test(NAME core COMMAND core_test ${CMAKE_CURRENT_SOURCE_DIR}/../examples)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  foreach(seed 1 2)
    add_test(NAME reference-${seed} COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_against_reference.py $<TARGET_FILE:pc2cc> 400 ${seed})
  endforeach()
endif()

if(PC2_BUILD_APP)
  find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia Test)
  if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    # Older Qt 6 releases link Apple's AGL framework without using it. Newer macOS
    # SDKs no longer have it.
    find_library(PC2_AGL AGL)
    if(NOT PC2_AGL)
      get_target_property(libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
      list(FILTER libs EXCLUDE REGEX "AGL")
      set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${libs}")
    endif()
  endif()
  set(CMAKE_AUTOMOC ON)
  add_library(studio STATIC
    app/canvas.cpp app/canvas.h app/cuedialog.cpp app/cuedialog.h app/mainwindow.cpp app/mainwindow.h
    app/pages.cpp app/pages.h app/player.cpp app/player.h app/propform.cpp app/propform.h
    app/session.cpp app/session.h app/widgets.cpp app/widgets.h)
  target_include_directories(studio PUBLIC app)
  target_link_libraries(studio PUBLIC pc2core Qt6::Widgets Qt6::Multimedia)

  add_executable(pc2studio WIN32 MACOSX_BUNDLE app/main.cpp)
  target_link_libraries(pc2studio PRIVATE studio)
  target_compile_definitions(pc2studio PRIVATE PC2_STUDIO_VERSION="${PROJECT_VERSION}")
  set_target_properties(pc2studio PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "PC2 Studio"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.github.whizbangpop.pc2studio"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
  install(TARGETS pc2studio pc2cc BUNDLE DESTINATION . RUNTIME DESTINATION bin)

  add_executable(app_test tests/app_test.cpp)
  target_link_libraries(app_test PRIVATE studio Qt6::Test)
  target_compile_definitions(app_test PRIVATE EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
  add_test(NAME app COMMAND app_test)
  set_tests_properties(app PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()
