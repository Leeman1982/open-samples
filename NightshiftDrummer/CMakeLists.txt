cmake_minimum_required(VERSION 3.22)

project(NightshiftDrummer VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
endif()

option(NS_BUILD_TESTS "Build the offline render / screenshot test" OFF)

# JUCE 8 (AGPLv3 / JUCE licence). Point FETCHCONTENT_SOURCE_DIR_JUCE at a local
# checkout to build offline.
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.17-security
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

set(NS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND NS_FORMATS AU)
endif()

juce_add_plugin(NightshiftDrummer
    COMPANY_NAME                "Nightshift"
    COMPANY_WEBSITE             ""
    PRODUCT_NAME                "Nightshift 84 Drummer"
    BUNDLE_ID                   "com.nightshift.ns84drummer"
    PLUGIN_MANUFACTURER_CODE    Nsft
    PLUGIN_CODE                 Ns84
    FORMATS                     ${NS_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Drum
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE)

# --- embedded content -------------------------------------------------------
file(GLOB NS_SAMPLE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Content/samples/*.flac")
juce_add_binary_data(NsContent
    HEADER_NAME NsData.h
    NAMESPACE   NsData
    SOURCES
        ${NS_SAMPLE_FILES}
        Content/library.json
        Content/grooves.zip
        Resources/fonts/VT323-Regular.ttf
        Resources/fonts/Jersey10-Regular.ttf)
set_target_properties(NsContent PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(NsContent PRIVATE /bigobj)
endif()

set(NS_SOURCES
    Source/SampleLibrary.cpp
    Source/Sf2.cpp
    Source/GrooveLibrary.cpp
    Source/DrumEngine.cpp
    Source/GroovePlayer.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/Theme.cpp
    Source/ui/Widgets.cpp
    Source/ui/Pages.cpp)

set(NS_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

set(NS_LIBS
    NsContent
    juce::juce_audio_utils
    juce::juce_audio_formats
    juce::juce_dsp)

target_sources(NightshiftDrummer PRIVATE ${NS_SOURCES})
target_include_directories(NightshiftDrummer PRIVATE Source)
target_compile_definitions(NightshiftDrummer PUBLIC ${NS_DEFINITIONS})
target_link_libraries(NightshiftDrummer
    PRIVATE ${NS_LIBS}
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# --- offline render + UI snapshot test (Linux CI / local) -------------------
if(NS_BUILD_TESTS)
    juce_add_console_app(NsRenderTest PRODUCT_NAME "NsRenderTest")
    target_sources(NsRenderTest PRIVATE tests/RenderTest.cpp ${NS_SOURCES})
    target_include_directories(NsRenderTest PRIVATE Source)
    target_compile_definitions(NsRenderTest PRIVATE ${NS_DEFINITIONS} JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1
                               JucePlugin_Name="Nightshift 84 Drummer")
    target_link_libraries(NsRenderTest
        PRIVATE ${NS_LIBS}
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
