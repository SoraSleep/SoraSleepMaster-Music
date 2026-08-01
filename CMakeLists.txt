cmake_minimum_required(VERSION 3.20)
project(SoraSleepMaster VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SORASLEEP_ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Brand/sorasleep-master-icon-256.png")
set(SORASLEEP_ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Brand/sorasleep-master-icon-32.png")

if (DEFINED ENV{JUCE_ROOT})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{JUCE_ROOT}")
endif()
if (DEFINED ENV{JUCE_PATH})
    list(APPEND CMAKE_PREFIX_PATH "$ENV{JUCE_PATH}")
endif()

find_package(JUCE CONFIG QUIET)
if (NOT JUCE_FOUND)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
    )
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SoraSleepMaster
    COMPANY_NAME "SoraSleep"
    COMPANY_COPYRIGHT "Copyright (c) 2026 SoraSleep"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    PRODUCES_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    FORMATS VST3
    PRODUCT_NAME "SoraSleep Master"
    COPY_PLUGIN_AFTER_BUILD OFF
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID com.sorasleep.sorasleepmaster
    ICON_BIG "${SORASLEEP_ICON_BIG}"
    ICON_SMALL "${SORASLEEP_ICON_SMALL}"
)

juce_generate_juce_header(SoraSleepMaster)

target_sources(SoraSleepMaster PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PluginEntryPoint.cpp
    Source/PresetManager.cpp
    Source/PluginParameters.h
)

target_compile_definitions(SoraSleepMaster PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(SoraSleepMaster PRIVATE juce::juce_audio_utils)

juce_add_gui_app(SoraSleepMasterStandalone
    COMPANY_NAME "SoraSleep"
    COMPANY_COPYRIGHT "Copyright (c) 2026 SoraSleep"
    PRODUCT_NAME "SoraSleep Master Standalone"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID com.sorasleep.sorasleepmaster.standalone
    ICON_BIG "${SORASLEEP_ICON_BIG}"
    ICON_SMALL "${SORASLEEP_ICON_SMALL}"
)

juce_generate_juce_header(SoraSleepMasterStandalone)

target_sources(SoraSleepMasterStandalone PRIVATE
    Source/StandaloneMain.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/PluginParameters.h
)

target_link_libraries(SoraSleepMasterStandalone PRIVATE juce::juce_audio_utils)

juce_add_console_app(SoraSleepMasterTests
    COMPANY_NAME "SoraSleep"
    COMPANY_COPYRIGHT "Copyright (c) 2026 SoraSleep"
    PRODUCT_NAME "SoraSleep Master Tests"
    VERSION ${PROJECT_VERSION}
)

juce_generate_juce_header(SoraSleepMasterTests)

target_sources(SoraSleepMasterTests PRIVATE
    Tests/TestRunner.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PresetManager.cpp
    Source/PluginParameters.h
)

target_include_directories(SoraSleepMasterTests PRIVATE Source)

target_link_libraries(SoraSleepMasterTests PRIVATE juce::juce_audio_utils)

set_target_properties(SoraSleepMaster PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
set_target_properties(SoraSleepMasterStandalone PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
set_target_properties(SoraSleepMasterTests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
