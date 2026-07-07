cmake_minimum_required(VERSION 3.16)
project(prism_ffmpeg_plugin VERSION 1.0.0 LANGUAGES C)

# ============================================================================
# Options
# ============================================================================

option(BUILD_SHARED_LIBS "Build shared libraries" ON)
option(PRISM_USE_SYSTEM_FFMPEG "Use system FFmpeg instead of bundled" OFF)

# ============================================================================
# Compiler Settings
# ============================================================================

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Output directories
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ============================================================================
# Find Dependencies
# ============================================================================

# Find Prism Core headers
if(NOT PRISM_CORE_DIR)
    # Default: look in the sibling prism-video-player repo
    set(PRISM_CORE_DIR "${CMAKE_SOURCE_DIR}/../prism-video-player/Native" CACHE PATH "Path to prism-video-player/Native")
endif()

# Convert to absolute path to handle relative paths correctly
get_filename_component(PRISM_CORE_DIR "${PRISM_CORE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")

if(EXISTS "${PRISM_CORE_DIR}/include/prism/prism.h")
    message(STATUS "Found Prism Core at: ${PRISM_CORE_DIR}")
    message(STATUS "Prism Core include: ${PRISM_CORE_DIR}/include")
else()
    message(FATAL_ERROR "Prism Core not found at ${PRISM_CORE_DIR}. Set PRISM_CORE_DIR to point to prism-video-player/Native")
endif()

# ============================================================================
# Prism Core (registry + loader)
#
# prism_plugin_register() calls prism_register_decoder(), which the core
# exports (a dllimport on Windows). The plugin therefore has to LINK a core
# that exports the registry API -- otherwise the register call is an unresolved
# symbol (this was why registration used to be a no-op). The two registry/loader
# sources are self-contained (only prism headers + libc, no Media Foundation /
# platform code), so a standalone plugin build compiles and links them here.
# In the integrated product, set PRISM_BUILD_CORE=OFF and link the prism_core
# built by prism-video-player instead of a private copy.
# ============================================================================

option(PRISM_BUILD_CORE "Build prism_core from PRISM_CORE_DIR sources and link it into the plugin" ON)

if(PRISM_BUILD_CORE)
    add_library(prism_core SHARED
        ${PRISM_CORE_DIR}/src/core/prism_plugin_registry.c
        ${PRISM_CORE_DIR}/src/core/prism_plugin_loader.c
    )
    target_include_directories(prism_core PUBLIC ${PRISM_CORE_DIR}/include)
    target_compile_definitions(prism_core PRIVATE PRISM_CORE_EXPORTS _CRT_SECURE_NO_WARNINGS)
    if(WIN32)
        set_target_properties(prism_core PROPERTIES OUTPUT_NAME "prism_core" PREFIX "" SUFFIX ".dll")
    elseif(APPLE)
        set_target_properties(prism_core PROPERTIES OUTPUT_NAME "prism_core" PREFIX "lib" SUFFIX ".dylib")
    else()
        set_target_properties(prism_core PROPERTIES OUTPUT_NAME "prism_core" PREFIX "lib" SUFFIX ".so")
        target_compile_options(prism_core PRIVATE -fPIC)
    endif()
endif()

# Find FFmpeg
if(PRISM_USE_SYSTEM_FFMPEG)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(AVCODEC REQUIRED libavcodec)
    pkg_check_modules(AVFORMAT REQUIRED libavformat)
    pkg_check_modules(AVUTIL REQUIRED libavutil)
    pkg_check_modules(SWSCALE REQUIRED libswscale)
    pkg_check_modules(SWRESAMPLE REQUIRED libswresample)

    set(FFMPEG_INCLUDE_DIRS
        ${AVCODEC_INCLUDE_DIRS}
        ${AVFORMAT_INCLUDE_DIRS}
        ${AVUTIL_INCLUDE_DIRS}
        ${SWSCALE_INCLUDE_DIRS}
        ${SWRESAMPLE_INCLUDE_DIRS}
    )

    set(FFMPEG_LIBRARIES
        ${AVCODEC_LIBRARIES}
        ${AVFORMAT_LIBRARIES}
        ${AVUTIL_LIBRARIES}
        ${SWSCALE_LIBRARIES}
        ${SWRESAMPLE_LIBRARIES}
    )

    set(FFMPEG_LIBRARY_DIRS
        ${AVCODEC_LIBRARY_DIRS}
        ${AVFORMAT_LIBRARY_DIRS}
        ${AVUTIL_LIBRARY_DIRS}
        ${SWSCALE_LIBRARY_DIRS}
        ${SWRESAMPLE_LIBRARY_DIRS}
    )
else()
    # Use bundled FFmpeg
    if(WIN32)
        set(FFMPEG_ROOT "${CMAKE_SOURCE_DIR}/ffmpeg/windows" CACHE PATH "FFmpeg root directory")
    elseif(APPLE)
        set(FFMPEG_ROOT "${CMAKE_SOURCE_DIR}/ffmpeg/macos" CACHE PATH "FFmpeg root directory")
    else()
        set(FFMPEG_ROOT "${CMAKE_SOURCE_DIR}/ffmpeg/linux" CACHE PATH "FFmpeg root directory")
    endif()

    set(FFMPEG_INCLUDE_DIRS "${FFMPEG_ROOT}/include")
    set(FFMPEG_LIBRARY_DIRS "${FFMPEG_ROOT}/lib")

    set(FFMPEG_LIBRARIES
        avcodec
        avformat
        avutil
        swscale
        swresample
    )

    if(NOT EXISTS "${FFMPEG_ROOT}")
        message(WARNING "FFmpeg not found at ${FFMPEG_ROOT}. You may need to download FFmpeg or set PRISM_USE_SYSTEM_FFMPEG=ON")
    endif()
endif()

# ============================================================================
# Platform Detection
# ============================================================================

if(WIN32)
    set(PRISM_PLATFORM "Windows")
    set(PRISM_PLUGIN_DIR "${CMAKE_SOURCE_DIR}/../prism-unity-plugin/Plugins/Windows/x86_64")
elseif(APPLE)
    set(PRISM_PLATFORM "macOS")
    set(PRISM_PLUGIN_DIR "${CMAKE_SOURCE_DIR}/../prism-unity-plugin/Plugins/macOS")
elseif(UNIX)
    set(PRISM_PLATFORM "Linux")
    set(PRISM_PLUGIN_DIR "${CMAKE_SOURCE_DIR}/../prism-unity-plugin/Plugins/Linux/x86_64")
endif()

message(STATUS "Building for: ${PRISM_PLATFORM}")
message(STATUS "Plugin output: ${PRISM_PLUGIN_DIR}")

# ============================================================================
# FFmpeg Plugin Library
# ============================================================================

set(PLUGIN_SOURCES
    src/ffmpeg_plugin.c
    src/ffmpeg_decoder.c
    src/ffmpeg_compat.c
)

set(PLUGIN_HEADERS
    include/prism_ffmpeg_plugin.h
)

add_library(prism_ffmpeg ${PLUGIN_SOURCES} ${PLUGIN_HEADERS})

target_include_directories(prism_ffmpeg
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${PRISM_CORE_DIR}/include
        ${FFMPEG_INCLUDE_DIRS}
)

target_link_directories(prism_ffmpeg PRIVATE ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(prism_ffmpeg PRIVATE ${FFMPEG_LIBRARIES})

# Link the core so prism_register_decoder resolves (see the Prism Core section).
if(PRISM_BUILD_CORE)
    target_link_libraries(prism_ffmpeg PRIVATE prism_core)
endif()

if(WIN32)
    target_compile_definitions(prism_ffmpeg PRIVATE
        PRISM_FFMPEG_EXPORTS
        _CRT_SECURE_NO_WARNINGS
        WIN32_LEAN_AND_MEAN
    )

    target_link_libraries(prism_ffmpeg PRIVATE
        ws2_32
        secur32
        bcrypt
    )

    set_target_properties(prism_ffmpeg PROPERTIES
        OUTPUT_NAME "prism_ffmpeg"
        PREFIX ""
        SUFFIX ".dll"
    )

elseif(APPLE)
    target_compile_options(prism_ffmpeg PRIVATE -fvisibility=hidden)

    set_target_properties(prism_ffmpeg PROPERTIES
        OUTPUT_NAME "prism_ffmpeg"
        PREFIX "lib"
        SUFFIX ".dylib"
        INSTALL_RPATH "@loader_path"
        BUILD_WITH_INSTALL_RPATH TRUE
    )

    target_link_libraries(prism_ffmpeg PRIVATE
        "-framework CoreFoundation"
        "-framework CoreMedia"
        "-framework CoreVideo"
        "-framework VideoToolbox"
    )

else()
    target_compile_options(prism_ffmpeg PRIVATE -fvisibility=hidden -fPIC)

    set_target_properties(prism_ffmpeg PROPERTIES
        OUTPUT_NAME "prism_ffmpeg"
        PREFIX "lib"
        SUFFIX ".so"
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH TRUE
    )

    target_link_libraries(prism_ffmpeg PRIVATE pthread m)
endif()

# ============================================================================
# Test Executable
# ============================================================================

option(BUILD_TESTS "Build test executables" ON)

if(BUILD_TESTS)
    add_executable(prism_ffmpeg_tests
        test/ffmpeg_stream_tests.c
    )

    target_include_directories(prism_ffmpeg_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/test
        ${PRISM_CORE_DIR}/include
        ${FFMPEG_INCLUDE_DIRS}
    )

    target_link_directories(prism_ffmpeg_tests PRIVATE ${FFMPEG_LIBRARY_DIRS})

    if(WIN32)
        target_compile_definitions(prism_ffmpeg_tests PRIVATE
            _CRT_SECURE_NO_WARNINGS
            WIN32_LEAN_AND_MEAN
        )
        target_link_libraries(prism_ffmpeg_tests PRIVATE
            prism_ffmpeg
            ${FFMPEG_LIBRARIES}
            ws2_32
            secur32
            bcrypt
        )
    elseif(APPLE)
        target_link_libraries(prism_ffmpeg_tests PRIVATE
            prism_ffmpeg
            ${FFMPEG_LIBRARIES}
            "-framework CoreFoundation"
            "-framework CoreMedia"
            "-framework CoreVideo"
            "-framework VideoToolbox"
        )
    else()
        target_link_libraries(prism_ffmpeg_tests PRIVATE
            prism_ffmpeg
            ${FFMPEG_LIBRARIES}
            pthread
            m
        )
    endif()

    set_target_properties(prism_ffmpeg_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    )

    message(STATUS "Building test executable: prism_ffmpeg_tests")
endif()

# Registration test: loads the built plugin and verifies it registers a decoder
# that prism_find_decoder() selects for real inputs (the any-codec check).
if(BUILD_TESTS AND PRISM_BUILD_CORE)
    add_executable(prism_ffmpeg_register_test test/register_test.c)
    target_include_directories(prism_ffmpeg_register_test PRIVATE ${PRISM_CORE_DIR}/include)
    target_link_libraries(prism_ffmpeg_register_test PRIVATE prism_core)
    if(NOT WIN32)
        target_link_libraries(prism_ffmpeg_register_test PRIVATE ${CMAKE_DL_LIBS})
    endif()
    set_target_properties(prism_ffmpeg_register_test PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    add_dependencies(prism_ffmpeg_register_test prism_ffmpeg)

    # Stage the plugin + core (and the FFmpeg DLLs on Windows) next to the test
    # exe so the runtime load of the plugin resolves its dependencies.
    add_custom_command(TARGET prism_ffmpeg_register_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:prism_ffmpeg> $<TARGET_FILE:prism_core>
            $<TARGET_FILE_DIR:prism_ffmpeg_register_test>)
    if(WIN32 AND NOT PRISM_USE_SYSTEM_FFMPEG AND EXISTS "${FFMPEG_ROOT}/bin")
        add_custom_command(TARGET prism_ffmpeg_register_test POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${FFMPEG_ROOT}/bin" $<TARGET_FILE_DIR:prism_ffmpeg_register_test>)
    endif()
    message(STATUS "Building registration test: prism_ffmpeg_register_test")
endif()

# ============================================================================
# Installation
# ============================================================================

install(TARGETS prism_ffmpeg
    LIBRARY DESTINATION ${PRISM_PLUGIN_DIR}
    RUNTIME DESTINATION ${PRISM_PLUGIN_DIR}
    ARCHIVE DESTINATION ${PRISM_PLUGIN_DIR}
)

# Ship the core the plugin links against (unless it is provided externally).
if(PRISM_BUILD_CORE)
    install(TARGETS prism_core
        LIBRARY DESTINATION ${PRISM_PLUGIN_DIR}
        RUNTIME DESTINATION ${PRISM_PLUGIN_DIR}
        ARCHIVE DESTINATION ${PRISM_PLUGIN_DIR}
    )
endif()

# Copy FFmpeg DLLs on Windows
if(WIN32 AND NOT PRISM_USE_SYSTEM_FFMPEG)
    if(EXISTS "${FFMPEG_ROOT}/bin")
        file(GLOB FFMPEG_DLLS "${FFMPEG_ROOT}/bin/*.dll")
        install(FILES ${FFMPEG_DLLS} DESTINATION ${PRISM_PLUGIN_DIR})
    endif()
endif()

# Install headers for development
install(FILES ${PLUGIN_HEADERS} DESTINATION include)

# ============================================================================
# Custom Targets
# ============================================================================

# Install to Unity Plugins folder
add_custom_target(install_plugin
    COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR} --prefix ${CMAKE_SOURCE_DIR}/..
    DEPENDS prism_ffmpeg
    COMMENT "Installing FFmpeg plugin to Unity Plugins folder"
)

# ============================================================================
# Configuration Summary
# ============================================================================

message(STATUS "")
message(STATUS "=== Prism FFmpeg Plugin Configuration ===")
message(STATUS "Platform: ${PRISM_PLATFORM}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Prism Core: ${PRISM_CORE_DIR}")
message(STATUS "FFmpeg: ${FFMPEG_ROOT}")
message(STATUS "System FFmpeg: ${PRISM_USE_SYSTEM_FFMPEG}")
message(STATUS "")
