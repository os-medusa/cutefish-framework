# SPDX-License-Identifier: BSD-3-Clause
cmake_minimum_required(VERSION 3.16)
project(CutefishSettingsModules VERSION 1.0.0 LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONC REQUIRED IMPORTED_TARGET json-c>=0.15)

# Deliberately no dependency on the desktop, Qt, DBus, or a specific host.
add_library(cutefish-settings-modules SHARED src/protocol.cpp src/manifest.cpp)
add_library(Cutefish::SettingsModules ALIAS cutefish-settings-modules)
set_target_properties(cutefish-settings-modules PROPERTIES
    EXPORT_NAME SettingsModules VERSION ${PROJECT_VERSION} SOVERSION 1)
target_compile_features(cutefish-settings-modules PUBLIC cxx_std_20)
target_include_directories(cutefish-settings-modules PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(cutefish-settings-modules PRIVATE PkgConfig::JSONC)
add_executable(cutefish-csm-validate src/validate.cpp)
set_target_properties(cutefish-csm-validate PROPERTIES EXPORT_NAME csm-validate)
target_link_libraries(cutefish-csm-validate PRIVATE Cutefish::SettingsModules)
# Keep the staging validator usable in non-system prefixes without LD_LIBRARY_PATH.
if(NOT IS_ABSOLUTE "${CMAKE_INSTALL_BINDIR}" AND NOT IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    file(RELATIVE_PATH _csm_bin_to_lib "/${CMAKE_INSTALL_BINDIR}" "/${CMAKE_INSTALL_LIBDIR}")
    set_property(TARGET cutefish-csm-validate PROPERTY INSTALL_RPATH "\$ORIGIN/${_csm_bin_to_lib}")
endif()

set(csm_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}")
set(csm_sdk_dir "${CMAKE_INSTALL_DATADIR}/cutefish/settings/sdk/1")
set(csm_examples_dir "${CMAKE_INSTALL_DATADIR}/cutefish/settings/examples/1")
set(csm_schema_dir "${CMAKE_INSTALL_DATADIR}/cutefish/settings/schema")
install(TARGETS cutefish-settings-modules cutefish-csm-validate EXPORT CSMTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES sdk/cutefish_csm.py DESTINATION "${csm_sdk_dir}")
# Examples are recipes, not discoverable installed settings pages.
install(DIRECTORY examples/ DESTINATION "${csm_examples_dir}" USE_SOURCE_PERMISSIONS)
# The source guide links to siblings. Keep those links valid in the versioned
# data layout too, without shipping a second set of schemas, SDK or recipes.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/docs/managed-settings-modules.md" _csm_guide)
string(REPLACE "../sdk/cutefish_csm.py" "../sdk/1/cutefish_csm.py" _csm_guide "${_csm_guide}")
string(REPLACE "../examples/" "../examples/1/" _csm_guide "${_csm_guide}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/managed-settings-modules.md" "${_csm_guide}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS docs/managed-settings-modules.md)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/managed-settings-modules.md"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/cutefish/settings/docs")
install(DIRECTORY schema/ DESTINATION "${csm_schema_dir}")
install(EXPORT CSMTargets FILE CutefishSettingsModulesTargets.cmake NAMESPACE Cutefish::
    DESTINATION "${csm_package_dir}")
configure_package_config_file(cmake/CutefishSettingsModulesConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/CutefishSettingsModulesConfig.cmake"
    INSTALL_DESTINATION "${csm_package_dir}" PATH_VARS csm_sdk_dir csm_examples_dir csm_schema_dir)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/CutefishSettingsModulesConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CutefishSettingsModulesConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CutefishSettingsModulesConfigVersion.cmake"
    DESTINATION "${csm_package_dir}")

# A build-tree package for parallel development, following Framework's convention.
# None of these source paths are baked into the installed, relocatable package.
set(_csm_build_pkg "${CMAKE_BINARY_DIR}/cmake/${PROJECT_NAME}")
file(MAKE_DIRECTORY "${_csm_build_pkg}")
export(EXPORT CSMTargets FILE "${_csm_build_pkg}/CutefishSettingsModulesTargets.cmake"
    NAMESPACE Cutefish::)
set(csm_sdk_dir "${CMAKE_CURRENT_SOURCE_DIR}/sdk")
set(csm_examples_dir "${CMAKE_CURRENT_SOURCE_DIR}/examples")
set(csm_schema_dir "${CMAKE_CURRENT_SOURCE_DIR}/schema")
configure_package_config_file(cmake/CutefishSettingsModulesConfig.cmake.in
    "${_csm_build_pkg}/CutefishSettingsModulesConfig.cmake"
    INSTALL_DESTINATION "${csm_package_dir}" PATH_VARS csm_sdk_dir csm_examples_dir csm_schema_dir)
configure_file("${CMAKE_CURRENT_BINARY_DIR}/CutefishSettingsModulesConfigVersion.cmake"
    "${_csm_build_pkg}/CutefishSettingsModulesConfigVersion.cmake" COPYONLY)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
endif()
if(BUILD_TESTING)
    add_executable(csm-contract-check tests/contract.cpp)
    target_link_libraries(csm-contract-check PRIVATE Cutefish::SettingsModules)
    add_test(NAME csm-contract COMMAND csm-contract-check "${CMAKE_CURRENT_SOURCE_DIR}/examples/managed-page")
    add_test(NAME csm-harbor-manifest COMMAND cutefish-csm-validate
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/harbor/org.example.Harbor.json")
    add_test(NAME csm-atlas-manifest COMMAND cutefish-csm-validate
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/managed-page/org.example.ChromaAtlas.json")
endif()
