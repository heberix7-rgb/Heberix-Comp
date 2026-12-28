cmake_minimum_required(VERSION 3.22)
project(HeberixComp VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(HEBERIX_TESTS "Compilar las pruebas" ON)
set(JUCE_DIR_LOCAL "" CACHE PATH "Carpeta local de JUCE (opcional)")

# Versión de JUCE con la que se probó el proyecto (9.0.7)
if(JUCE_DIR_LOCAL)
    add_subdirectory("${JUCE_DIR_LOCAL}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 2c30378c68f3a28774cb91b27bd2321992767d96)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(HeberixComp
    PRODUCT_NAME "HEBERIX COMP"
    COMPANY_NAME "Heberix"
    PLUGIN_MANUFACTURER_CODE Hbrx
    PLUGIN_CODE Hcmp
    FORMATS VST3
    VST3_CATEGORIES Fx Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(HeberixComp PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(HeberixComp PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(UNIX AND NOT APPLE)
    # Extensiones X11 opcionales: se desactivan si no están sus cabeceras
    include(CheckIncludeFileCXX)
    foreach(pair "XRANDR:X11/extensions/Xrandr.h" "XINERAMA:X11/extensions/Xinerama.h" "XCURSOR:X11/Xcursor/Xcursor.h" "XINPUT:X11/extensions/XInput2.h")
        string(REPLACE ":" ";" parts "${pair}")
        list(GET parts 0 name)
        list(GET parts 1 header)
        check_include_file_cxx("${header}" HAVE_${name})
        if(NOT HAVE_${name})
            target_compile_definitions(HeberixComp PUBLIC JUCE_USE_${name}=0)
        endif()
    endforeach()
endif()

target_link_libraries(HeberixComp
    PRIVATE juce::juce_audio_processors juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(HEBERIX_TESTS)
    enable_testing()
    add_executable(HeberixTests Tests/Tests.cpp)
    target_link_libraries(HeberixTests PRIVATE HeberixComp)
    target_include_directories(HeberixTests PRIVATE Source
        $<TARGET_PROPERTY:HeberixComp,INCLUDE_DIRECTORIES>)
    target_compile_definitions(HeberixTests PRIVATE
        $<TARGET_PROPERTY:HeberixComp,COMPILE_DEFINITIONS>)
    add_test(NAME heberix COMMAND HeberixTests)
endif()
