cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(CMakeLists.buildnumber)
include(CMakeLists.nuget)

# vcpkg (manifest mode, see vcpkg.json): libarchive for the toolbar icon-set import.
# The toolchain must be selected before project(). Order: explicit -DCMAKE_TOOLCHAIN_FILE, VCPKG_ROOT,
# VCPKG_INSTALLATION_ROOT (GitHub Actions), then the vcpkg bundled with the Visual Studio instance.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    foreach(vcpkg_candidate "$ENV{VCPKG_ROOT}" "$ENV{VCPKG_INSTALLATION_ROOT}" "${CMAKE_GENERATOR_INSTANCE}/VC/vcpkg")
        if(vcpkg_candidate AND EXISTS "${vcpkg_candidate}/scripts/buildsystems/vcpkg.cmake")
            set(CMAKE_TOOLCHAIN_FILE "${vcpkg_candidate}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "vcpkg toolchain")
            break()
        endif()
    endforeach()
endif()
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    message(FATAL_ERROR "vcpkg not found (libarchive is required, see vcpkg.json): set VCPKG_ROOT, pass -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake, or pass -DCMAKE_GENERATOR_INSTANCE=<Visual Studio install dir> to use the vcpkg bundled with Visual Studio.")
endif()
if(NOT DEFINED VCPKG_TARGET_TRIPLET)
    # static CRT, matches CMAKE_MSVC_RUNTIME_LIBRARY (MultiThreaded)
    set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "vcpkg triplet")
endif()
MESSAGE("Building DebugViewpp version: ${DEBUGVIEW_VERSION}")

project(
  debugviewpp
  VERSION ${DEBUGVIEW_VERSION}
  DESCRIPTION "DebugView++, collects, views, filters your application logs"
  HOMEPAGE_URL "https://github.com/CobaltFusion/DebugViewPP"
  LANGUAGES CXX C
)

enable_testing()

find_package(LibArchive REQUIRED) # vcpkg manifest dependency, see vcpkg.json
# FindLibArchive records a single library file, and vcpkg's debug directory comes first on the search path, so a
# Release build would link the debug build (compiled against the debug CRT). Select the matching build per configuration.
set(libarchive_triplet_dir "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
if(TARGET LibArchive::LibArchive AND EXISTS "${libarchive_triplet_dir}/lib/archive.lib")
    set_target_properties(LibArchive::LibArchive PROPERTIES
        IMPORTED_LOCATION "${libarchive_triplet_dir}/lib/archive.lib"
        IMPORTED_LOCATION_DEBUG "${libarchive_triplet_dir}/debug/lib/archive.lib")
endif()
# GoogleTest is the test framework. It is fetched at configure time, pinned to a release. The static runtime that is set above
# (CMAKE_MSVC_RUNTIME_LIBRARY) is used for it too. The project warning options (/WX) are not applied to it.
include(FetchContent)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt OFF CACHE BOOL "" FORCE)
FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.17.0
    GIT_SHALLOW    TRUE
    SYSTEM
)
FetchContent_MakeAvailable(googletest)

add_compile_options(/MP)

if(BUILD_WITH_ASAN)
    add_compile_options(/fsanitize=address /D_DISABLE_VECTOR_ANNOTATION=0)
    message("-- build with ASAN enabled")
endif(BUILD_WITH_ASAN)

if (NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/bin")
endif()

set(PROJECT_UTILS_DIRECTORY "${PROJECT_SOURCE_DIR}/utils")

add_library(project_definitions INTERFACE)
add_library(project_compile_features INTERFACE)
add_library(project_compile_options INTERFACE)
add_library(msvc_gui_link_options INTERFACE)
add_library(msvc_console_link_options INTERFACE)

# ATL/MFC include path detection (needed for VS 2026+ where UseOfAtl is not auto-set by CMake)
if(MSVC)
    get_filename_component(MSVC_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(ATL_INCLUDE_DIR "${MSVC_COMPILER_DIR}/../../../atlmfc/include" REALPATH)
    if(EXISTS "${ATL_INCLUDE_DIR}")
        message(STATUS "ATL include: ${ATL_INCLUDE_DIR}")
        target_include_directories(project_definitions INTERFACE "${ATL_INCLUDE_DIR}")
    else()
        message(WARNING "ATL include directory not found: ${ATL_INCLUDE_DIR}")
    endif()
endif()

target_compile_features(project_compile_features INTERFACE cxx_constexpr cxx_auto_type cxx_final cxx_std_20)
target_compile_definitions(project_definitions
    INTERFACE
    UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    _WINSOCK_DEPRECATED_NO_WARNINGS
    WIN32
    WIN64
    _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
    "_WIN32_WINNT=0x0601"
)
# "_ITERATOR_DEBUG_LEVEL=0" # trips over debug/release mismatches

# /Oy and /RELEASE are added to avoid tripping malware detection
# this is quite random, ymmv
target_compile_options(project_compile_options INTERFACE /utf-8 /Oy)
target_link_options(msvc_gui_link_options INTERFACE /SUBSYSTEM:WINDOWS /NOLOGO /RELEASE /WX)
target_link_options(msvc_console_link_options INTERFACE /SUBSYSTEM:CONSOLE /NOLOGO /RELEASE /WX)

# warnings, all warnings are errors (/WX for the compiler, and for the linker above)
target_compile_options(project_compile_options INTERFACE /W4 /w14242 /w14254 /w14263 /w14265 /w14287 /w14289 /w14296 /w14311 /w14545 /w14546 /w14547 /w14549 /w14555 /w14640 /w14826 /w14905 /w14906 /w14928 /WX)

add_library(project::definitions ALIAS project_definitions)
add_library(project::compile_features ALIAS project_compile_features)
add_library(project::compile_options ALIAS project_compile_options)
add_library(project::gui_link_options ALIAS msvc_gui_link_options)
add_library(project::console_link_options ALIAS msvc_console_link_options)

add_subdirectory(application)

set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT Debugviewpp)

message("")
message("configuration:        ${CMAKE_BUILD_TYPE}")
message("will be built in:     ${CMAKE_BINARY_DIR}")
message("CMAKE_C_COMPILER:     ${CMAKE_C_COMPILER}")
message("CMAKE_CXX_COMPILER:   ${CMAKE_CXX_COMPILER}")
message("will be installed in: ${CMAKE_INSTALL_PREFIX}")
message("\n")
