cmake_minimum_required(VERSION 3.21)

# A release tag is the canonical version source. Only explicit -DIDP_VERSION
# overrides belong in the cache, so switching tags recomputes the default.
set(idp_tag_version "")
find_program(IDP_GIT_EXECUTABLE git)
if(IDP_GIT_EXECUTABLE AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${IDP_GIT_EXECUTABLE}" describe --tags --exact-match
                --match "v[0-9]*.[0-9]*.[0-9]*"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE idp_exact_tag
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE idp_exact_tag_result)
    if(idp_exact_tag_result EQUAL 0)
        string(REGEX REPLACE "^v" "" idp_tag_version "${idp_exact_tag}")
        if(NOT idp_tag_version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
            message(FATAL_ERROR
                "Release tag '${idp_exact_tag}' must have the form v1.2.3")
        endif()
    endif()
endif()

if(NOT DEFINED IDP_VERSION)
    if(idp_tag_version)
        set(IDP_VERSION "${idp_tag_version}")
    else()
        set(idp_manifest "${CMAKE_CURRENT_SOURCE_DIR}/scripts/cmake/vcpkg.json")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${idp_manifest}")
        file(READ "${idp_manifest}" idp_manifest_json)
        string(JSON IDP_VERSION GET "${idp_manifest_json}" "version-semver")
    endif()
endif()

if(NOT IDP_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR
        "IDP_VERSION '${IDP_VERSION}' must have the form 1.2.3")
endif()
if(idp_tag_version AND NOT IDP_VERSION STREQUAL idp_tag_version)
    message(FATAL_ERROR
        "IDP_VERSION '${IDP_VERSION}' does not match release tag "
        "'v${idp_tag_version}'")
endif()

# Release builds get their libraries from vcpkg (-DCMAKE_TOOLCHAIN_FILE=...
# vcpkg.cmake). Its manifest lives in scripts/cmake/ rather than next to this
# file; the toolchain reads VCPKG_MANIFEST_DIR when project() loads it.
set(VCPKG_MANIFEST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/scripts/cmake" CACHE PATH
    "Directory containing the vcpkg.json manifest")
project(idp-emu VERSION ${IDP_VERSION} LANGUAGES C CXX)
file(WRITE "${CMAKE_BINARY_DIR}/idp-version.txt" "${PROJECT_VERSION}\n")
if(idp_tag_version)
    message(STATUS "Release version: ${PROJECT_VERSION} (from tag v${idp_tag_version})")
else()
    message(STATUS "Release version: ${PROJECT_VERSION} (untagged build)")
endif()

option(IDP_STATIC_RUNTIME
    "Link the compiler runtime statically where the platform supports it" ON)
option(IDP_BUILD_PROBES
    "Build developer-only floppy and GDP diagnostic probes" OFF)
option(IDP_RELEASE_IPO
    "Enable interprocedural optimization in Release builds" ON)
set(IDP_IMGUI_REF "docking" CACHE STRING
    "Dear ImGui revision (branch, tag or commit)")
mark_as_advanced(IDP_IMGUI_REF)
set(IDP_JSON_REF "develop" CACHE STRING
    "nlohmann/json revision (branch, tag or commit)")
mark_as_advanced(IDP_JSON_REF)
set(IDP_STB_REF "master" CACHE STRING
    "stb single-file libraries revision (branch, tag or commit)")
mark_as_advanced(IDP_STB_REF)
set(IDP_UDAP_REF "main" CACHE STRING
    "udap debugger library revision (branch, tag or commit)")
mark_as_advanced(IDP_UDAP_REF)
set(IDP_RETROVAULT_REF "main" CACHE STRING
    "squid-server revision providing the Retro Vault request implementation")
mark_as_advanced(IDP_RETROVAULT_REF)
set(IDP_LIBSQUID_REF "main" CACHE STRING
    "libsquid wire protocol implementation revision")
mark_as_advanced(IDP_LIBSQUID_REF)
set(IDP_LIBSQUID_SOURCE_DIR "" CACHE PATH
    "Explicitly use a local libsquid checkout instead of the fetched revision")
mark_as_advanced(IDP_LIBSQUID_SOURCE_DIR)

# The emulator advances many small chip models for every 4 MHz guest clock.
# Release IPO lets the compiler inline and simplify those calls across source
# files, which is particularly important for the GDP video controllers.
if(IDP_RELEASE_IPO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT IDP_IPO_SUPPORTED OUTPUT IDP_IPO_ERROR)
    if(IDP_IPO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(WARNING
            "Release interprocedural optimization is unavailable: ${IDP_IPO_ERROR}")
    endif()
endif()

if(IDP_STATIC_RUNTIME AND MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_C_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Keep every intermediate, test, and probe in the build tree. Only
# cmake --install populates the clean, copyable bin/ release tree.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/runtime")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/shared-runtime")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/runtime")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/shared-runtime")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}/lib")
endforeach()

if(APPLE)
    set(CMAKE_INSTALL_RPATH "@loader_path/../shared")
elseif(UNIX)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../shared")
endif()
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)

if(UNIX AND NOT APPLE)
    find_program(IDP_PATCHELF_EXECUTABLE patchelf REQUIRED)
    configure_file(scripts/package/fix-linux-rpaths.cmake.in
                   "${CMAKE_BINARY_DIR}/fix-linux-rpaths.cmake" @ONLY)
endif()

# Set default build type to Debug if none specified
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type (default Debug)" FORCE)
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Enable debug symbols and useful flags in Debug mode
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(DEBUG)
    if(MSVC)
        add_compile_options(/W4 /Od /Zi)
    else()
        add_compile_options(-g -O0 -Wall -Wextra -Wno-unused-parameter)
    endif()
endif()

# --- SDL2 (system) ---
find_package(SDL2 REQUIRED)
find_package(PNG REQUIRED)

# --- OpenGL ---
find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
find_package(CURL QUIET)
if(NOT CURL_FOUND)
    find_program(IDP_CURL_CONFIG_EXECUTABLE curl-config)
    if(IDP_CURL_CONFIG_EXECUTABLE)
        execute_process(
            COMMAND "${IDP_CURL_CONFIG_EXECUTABLE}" --prefix
            OUTPUT_VARIABLE idp_curl_prefix
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE idp_curl_prefix_result)
        if(idp_curl_prefix_result EQUAL 0)
            list(PREPEND CMAKE_PREFIX_PATH "${idp_curl_prefix}")
            find_package(CURL QUIET)
        endif()
    endif()
endif()
if(NOT CURL_FOUND)
    message(FATAL_ERROR
        "Internal Retro Vault support requires the libcurl development package")
endif()

# FindCURL may discover a complete non-system runtime (for example Conda)
# while PNG and OpenGL have already been found in the system runtime. Linking
# both sets gives CMake no safe RPATH order: either set can hide ABI-sensitive
# libraries from the other. When curl's runtime contains matching libraries,
# keep the complete dependency set in that one runtime.
if(UNIX AND NOT APPLE)
    set(idp_curl_library "")
    foreach(idp_curl_location_property
            IMPORTED_LOCATION
            IMPORTED_LOCATION_RELEASE
            IMPORTED_LOCATION_DEBUG)
        get_target_property(idp_curl_location CURL::libcurl
                            ${idp_curl_location_property})
        if(idp_curl_location AND EXISTS "${idp_curl_location}")
            set(idp_curl_library "${idp_curl_location}")
            break()
        endif()
    endforeach()

    if(idp_curl_library)
        get_filename_component(idp_curl_library_directory
                               "${idp_curl_library}" DIRECTORY)
        list(FIND CMAKE_PLATFORM_IMPLICIT_LINK_DIRECTORIES
             "${idp_curl_library_directory}" idp_curl_implicit_index)
        if(idp_curl_implicit_index EQUAL -1)
            find_file(idp_runtime_zlib
                NAMES libz.so.1
                PATHS "${idp_curl_library_directory}"
                NO_DEFAULT_PATH)
            find_file(idp_runtime_png
                NAMES libpng16.so.16
                PATHS "${idp_curl_library_directory}"
                NO_DEFAULT_PATH)
            find_file(idp_runtime_opengl
                NAMES libOpenGL.so.0
                PATHS "${idp_curl_library_directory}"
                NO_DEFAULT_PATH)
            find_file(idp_runtime_glx
                NAMES libGLX.so.0
                PATHS "${idp_curl_library_directory}"
                NO_DEFAULT_PATH)

            if(idp_runtime_zlib AND idp_runtime_png AND
               idp_runtime_opengl AND idp_runtime_glx)
                foreach(idp_imported_configuration "" _RELEASE _DEBUG)
                    set_property(TARGET ZLIB::ZLIB PROPERTY
                        IMPORTED_LOCATION${idp_imported_configuration}
                        "${idp_runtime_zlib}")
                    set_property(TARGET PNG::PNG PROPERTY
                        IMPORTED_LOCATION${idp_imported_configuration}
                        "${idp_runtime_png}")
                    set_property(TARGET OpenGL::OpenGL PROPERTY
                        IMPORTED_LOCATION${idp_imported_configuration}
                        "${idp_runtime_opengl}")
                    set_property(TARGET OpenGL::GLX PROPERTY
                        IMPORTED_LOCATION${idp_imported_configuration}
                        "${idp_runtime_glx}")
                endforeach()
                message(STATUS
                    "Using curl-compatible runtime libraries from "
                    "${idp_curl_library_directory}")
            endif()
        endif()
    endif()
endif()

if(WIN32)
    find_package(GLEW REQUIRED)
    add_compile_definitions(SDL_MAIN_HANDLED WIN32_LEAN_AND_MEAN NOMINMAX)
    # Winsock is a platform service; vcpkg provides the remaining libraries as
    # static archives for release builds.
    link_libraries(GLEW::GLEW ws2_32)
endif()

# --- Source packages (third_party/, see scripts/cmake/IdpPackages.cmake) ---
include(scripts/cmake/IdpPackages.cmake)

# Dear ImGui's docking branch provides the multi-viewport support.
idp_fetch_package(imgui https://github.com/ocornut/imgui.git
    "${IDP_IMGUI_REF}" imgui_SOURCE_DIR)

# Compile the platform-neutral Retro Vault request/JSON core and the exact
# portable Squid wire engine into the emulator. The POSIX squid-server
# executable, serial transport and plugin loader are not built or shipped.
idp_fetch_package(squid-server https://github.com/retro-plastics/squid-server.git
    "${IDP_RETROVAULT_REF}" retrovault_gateway_SOURCE_DIR)
set(IDP_RETROVAULT_SOURCE_DIRECTORY
    "${retrovault_gateway_SOURCE_DIR}/lib/retrovault")

if(IDP_LIBSQUID_SOURCE_DIR)
    set(IDP_LIBSQUID_SOURCE_DIRECTORY "${IDP_LIBSQUID_SOURCE_DIR}")
else()
    idp_fetch_package(libsquid https://github.com/retro-plastics/libsquid.git
        "${IDP_LIBSQUID_REF}" IDP_LIBSQUID_SOURCE_DIRECTORY)
endif()

idp_fetch_package(json https://github.com/nlohmann/json.git
    "${IDP_JSON_REF}" IDP_JSON_SOURCE_DIRECTORY)
add_subdirectory("${IDP_JSON_SOURCE_DIRECTORY}"
    "${CMAKE_BINARY_DIR}/third_party/json" EXCLUDE_FROM_ALL)

# stb_image_write supplies the JPEG encoder of the MJPEG/AVI screen recorder.
idp_fetch_package(stb https://github.com/nothings/stb.git
    "${IDP_STB_REF}" IDP_STB_SOURCE_DIRECTORY)
add_library(idp_stb INTERFACE)
target_include_directories(idp_stb SYSTEM INTERFACE "${IDP_STB_SOURCE_DIRECTORY}")

# udap DAP debugger (https://github.com/retro-vault/udap). Only the reusable
# libraries are built here: libdap (DAP protocol) and the SDCC CDB/MAP
# parsers. udap's own CMake files are not used because they assume udap is
# the top-level project.
idp_fetch_package(udap https://github.com/retro-vault/udap.git
    "${IDP_UDAP_REF}" UDAP_DIR)

set(IDP_IMGUI_OPENGL3_BACKEND
    "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp")
if(WIN32)
    # The application already initializes GLEW after creating its OpenGL
    # context. Reuse that loader in Dear ImGui as well: ImGui's private GL3W
    # loader can fail on otherwise valid fresh Windows installations even
    # after GLEW has loaded the same context successfully.
    set(IDP_IMGUI_OPENGL3_BACKEND
        "${CMAKE_SOURCE_DIR}/src/gui/imgui_impl_opengl3_glew.cpp")
endif()

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${IDP_IMGUI_OPENGL3_BACKEND}
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC SDL2::SDL2 OpenGL::GL)
if(WIN32)
    target_link_libraries(imgui_lib PUBLIC GLEW::GLEW)
endif()

file(GLOB UDAP_DAP_SOURCES ${UDAP_DIR}/lib/dap/*.cpp)
add_library(udap_dap STATIC ${UDAP_DAP_SOURCES})
target_include_directories(udap_dap
    PUBLIC ${UDAP_DIR}/include
    PRIVATE ${UDAP_DIR}/lib/dap
)
target_link_libraries(udap_dap PUBLIC nlohmann_json::nlohmann_json)

file(GLOB UDAP_SDCC_SOURCES ${UDAP_DIR}/lib/sdcc/*.cpp)
add_library(udap_sdcc STATIC ${UDAP_SDCC_SOURCES})
target_include_directories(udap_sdcc PUBLIC ${UDAP_DIR}/include)

# Subdirectories
add_subdirectory(lib/chipsex)
add_subdirectory(src)

enable_testing()
add_subdirectory(tests)

configure_file(scripts/package/release-manifest.txt.in
               "${CMAKE_BINARY_DIR}/release-manifest.txt" @ONLY)
