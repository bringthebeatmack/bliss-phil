cmake_minimum_required(VERSION 3.22)

# Mac: one build that runs on both Apple Silicon and Intel Macs
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Oldest macOS supported")

project(BlissPhil VERSION 0.1.0)

# VST3 everywhere, plus Audio Unit on Mac (for Logic and GarageBand)
set(BLISS_FORMATS VST3)
if(APPLE)
    list(APPEND BLISS_FORMATS AU)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime, so people can load the plugin without installing
# the Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(BlissPhil
    COMPANY_NAME "Upgraded"
    BUNDLE_ID com.upgraded.blissphil
    PLUGIN_MANUFACTURER_CODE Upgd
    PLUGIN_CODE Blph
    FORMATS ${BLISS_FORMATS}
    PRODUCT_NAME "Bliss Phil"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice)

set(BLISS_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(BlissPhil PRIVATE ${BLISS_SOURCES})

set(BLISS_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_compile_definitions(BlissPhil PUBLIC ${BLISS_DEFINITIONS})

juce_add_binary_data(BlissAssets SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/upgraded-logo.png
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/btbm-logo.png)

target_link_libraries(BlissPhil
    PRIVATE
        BlissAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline tests (not part of the plugin build).
option(BLISS_BUILD_TESTS "Build the offline tests" OFF)
if(BLISS_BUILD_TESTS)
    add_executable(BlissEngineTest tests/EngineTest.cpp)

    juce_add_console_app(BlissProcessorTest PRODUCT_NAME "BlissProcessorTest")
    target_sources(BlissProcessorTest PRIVATE tests/ProcessorTest.cpp ${BLISS_SOURCES})
    target_compile_definitions(BlissProcessorTest PRIVATE ${BLISS_DEFINITIONS} JucePlugin_Name="Bliss Phil")
    target_link_libraries(BlissProcessorTest PRIVATE BlissAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)

    juce_add_gui_app(BlissSnapshot PRODUCT_NAME "BlissSnapshot")
    target_sources(BlissSnapshot PRIVATE tests/Snapshot.cpp ${BLISS_SOURCES})
    target_compile_definitions(BlissSnapshot PRIVATE ${BLISS_DEFINITIONS} JucePlugin_Name="Bliss Phil")
    target_link_libraries(BlissSnapshot PRIVATE BlissAssets juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endif()
