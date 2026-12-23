cmake_minimum_required(VERSION 3.16)

project(CutefishFramework
    VERSION 1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

include(GNUInstallDirs)
include(CTest)
include(CutefishFrameworkHelpers)

# Build just the provider SDK / native wire library without PDFium or Toolkit.
option(CUTEFISH_SETTINGS_MODULES_ONLY "Only build the independent CSM package" OFF)
add_subdirectory(settings-modules)
if(CUTEFISH_SETTINGS_MODULES_ONLY)
    return()
endif()

add_subdirectory(clients)
add_subdirectory(files)
add_subdirectory(pdf)

cutefish_add_translations(cutefish-framework SOURCES clients common files)
