cmake_minimum_required(VERSION 3.21)

project(DockDock VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(MSVC)
  add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Quick)

include(CTest)

add_subdirectory(app)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

option(DOCKDOCK_PLASMA "Build the legacy double-space Plasma launcher plugin" OFF)

if(DOCKDOCK_PLASMA AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(ECM REQUIRED NO_MODULE)
  list(PREPEND CMAKE_MODULE_PATH "${ECM_MODULE_PATH}")
  include(KDEInstallDirs6)
  add_subdirectory(plasma)
endif()
