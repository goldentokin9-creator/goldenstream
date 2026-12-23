cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)
project(GoldenStream VERSION 1.2.0 LANGUAGES CXX)

# Statically link the MSVC runtime so GoldenStream.exe runs on a clean
# Windows 10/11 PC without the Visual C++ Redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# A local JUCE checkout can be supplied with -DJUCE_DIR=C:/JUCE.
# Otherwise CMake fetches the pinned upstream release on first configure.
if (DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
else()
    include(FetchContent)
    set(JUCE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(JUCE_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
    set(JUCE_ENABLE_MODULE_SOURCE_GROUPS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(GoldenStream
    PRODUCT_NAME "GoldenStream"
    COMPANY_NAME "GoldenStream Audio"
    VERSION "${PROJECT_VERSION}")
juce_generate_juce_header(GoldenStream)

target_sources(GoldenStream PRIVATE Source/Main.cpp)
target_compile_definitions(GoldenStream PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_APPLICATION_NAME_STRING="GoldenStream"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(GoldenStream PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

if (MSVC)
    target_compile_options(GoldenStream PRIVATE /W4 /permissive- /EHsc)
    target_compile_definitions(GoldenStream PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
