cmake_minimum_required(VERSION 3.22)

project(SynthCatMasteringToolkit VERSION 0.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ------------------------------------------------------------------ options
option(SYNTHCAT_BUILD_VST3        "Build the VST3 plugin"                 ON)
option(SYNTHCAT_BUILD_STANDALONE  "Build the standalone application"      OFF)
option(SYNTHCAT_BUILD_TESTS       "Build the automated DSP test runner"   ON)
set(SYNTHCAT_JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (default: third_party/JUCE, then FetchContent)")

# Distribution default: selectable multiband, bypassed by default. Fixed/disabled variants remain for tests.
set(SYNTHCAT_EXPERIMENTAL_MULTIBAND "SELECTABLE" CACHE STRING "Multiband factory mode: OFF, IIR, FIR or SELECTABLE")
set_property(CACHE SYNTHCAT_EXPERIMENTAL_MULTIBAND PROPERTY STRINGS OFF IIR FIR SELECTABLE)
if(SYNTHCAT_EXPERIMENTAL_MULTIBAND STREQUAL "OFF")
    set(multiband_mode 0)
elseif(SYNTHCAT_EXPERIMENTAL_MULTIBAND STREQUAL "IIR")
    set(multiband_mode 1)
elseif(SYNTHCAT_EXPERIMENTAL_MULTIBAND STREQUAL "FIR")
    set(multiband_mode 2)
elseif(SYNTHCAT_EXPERIMENTAL_MULTIBAND STREQUAL "SELECTABLE")
    set(multiband_mode 3)
else()
    message(FATAL_ERROR "SYNTHCAT_EXPERIMENTAL_MULTIBAND must be OFF, IIR, FIR or SELECTABLE")
endif()
set_property(SOURCE Source/PluginProcessor.cpp APPEND PROPERTY COMPILE_DEFINITIONS SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE=${multiband_mode})

# ------------------------------------------------------------------ JUCE
if(SYNTHCAT_JUCE_DIR)
    add_subdirectory("${SYNTHCAT_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    add_subdirectory(third_party/JUCE JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.8
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ------------------------------------------------------------------ formats
set(SYNTHCAT_FORMATS "")
if(SYNTHCAT_BUILD_VST3)
    list(APPEND SYNTHCAT_FORMATS VST3)
endif()
if(SYNTHCAT_BUILD_STANDALONE)
    list(APPEND SYNTHCAT_FORMATS Standalone)
endif()

juce_add_plugin(SynthCatMasteringToolkit
    COMPANY_NAME                SynthCat
    PLUGIN_MANUFACTURER_CODE    SyCt
    PLUGIN_CODE                 SCmt
    PRODUCT_NAME                "SynthCat Mastering Toolkit"
    FORMATS                     ${SYNTHCAT_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Mastering Dynamics Analyzer)

# ------------------------------------------------------------------ assets
juce_add_binary_data(SynthCatAssets SOURCES Source/Resources/synthcat_logo.png)
set_target_properties(SynthCatAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ------------------------------------------------------------------ sources
set(SYNTHCAT_SOURCES
    Source/PluginProcessor.cpp
    Source/DSP/Chain/ModuleChain.cpp
    Source/State/PluginState.cpp
    Source/DSP/LoudnessMeter/IntegratedLoudnessGate.cpp
    Source/DSP/LoudnessMeter/KWeighting.cpp
    Source/DSP/LoudnessMeter/LoudnessHistogram.cpp
    Source/DSP/LoudnessMeter/LoudnessMeter.cpp
    Source/DSP/TruePeakMeter/TruePeakInterpolator.cpp
    Source/DSP/Metering/MeteringEngine.cpp
    Source/GUI/Meters/LoudnessPanel.cpp
    Source/GUI/Meters/AnalysisPanel.cpp
    Source/GUI/Modules/SaturationPanel.cpp
    Source/GUI/Modules/LimiterPanel.cpp
    Source/GUI/Modules/ThreeBandPanel.cpp
    Source/PluginEditor.cpp
    Source/GUI/Theme/SynthCatLookAndFeel.cpp
    Source/GUI/Meters/PeakMeter.cpp
    Source/GUI/Components/LabelledKnob.cpp)

target_sources(SynthCatMasteringToolkit PRIVATE ${SYNTHCAT_SOURCES})
target_include_directories(SynthCatMasteringToolkit PUBLIC Source)

# Preserve identical rounding for symmetric DSP lanes and the reference tests.
# GCC 15 can otherwise contract only one inlined evaluation into an FMA.
# PUBLIC also applies the policy to SynthCatTests (which includes DSP headers).
if(MSVC)
    target_compile_options(SynthCatMasteringToolkit PUBLIC $<$<COMPILE_LANGUAGE:CXX>:/fp:precise>)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(SynthCatMasteringToolkit PUBLIC $<$<COMPILE_LANGUAGE:CXX>:-ffp-contract=off>)
endif()

# Embed the checked-out Git revision, or explicitly mark unversioned source archives.
find_package(Git QUIET)
set(SYNTHCAT_BUILD_REVISION "unknown")
if(Git_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE revision_result OUTPUT_VARIABLE revision_text
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(revision_result EQUAL 0 AND revision_text MATCHES "^[0-9a-f]+$")
        set(SYNTHCAT_BUILD_REVISION "${revision_text}")
    endif()
endif()
target_compile_definitions(SynthCatMasteringToolkit PRIVATE SYNTHCAT_BUILD_REVISION="${SYNTHCAT_BUILD_REVISION}"
    SYNTHCAT_RELEASE_SUFFIX="-RC1")

target_compile_definitions(SynthCatMasteringToolkit PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(SynthCatMasteringToolkit
    PRIVATE
        SynthCatAssets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------ tests
if(SYNTHCAT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(Source/Tests)
endif()
