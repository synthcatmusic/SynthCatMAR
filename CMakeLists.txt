cmake_minimum_required(VERSION 3.22)

project(SynthCatMasteringToolkit VERSION 0.7.1 LANGUAGES C CXX)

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
option(SYNTHCAT_EXPERIMENTAL_EQ "Enable the legacy Phase 8.9a experimental EQ in the factory" OFF)
if(SYNTHCAT_EXPERIMENTAL_EQ)
    set_property(SOURCE Source/PluginProcessor.cpp APPEND PROPERTY COMPILE_DEFINITIONS SYNTHCAT_EXPERIMENTAL_EQ=1)
endif()
option(SYNTHCAT_EXPERIMENTAL_EQ_FIXED "Enable fixed-topology Phase 8.9c EQ" OFF)
if(SYNTHCAT_EXPERIMENTAL_EQ_FIXED)
    set_property(SOURCE Source/PluginProcessor.cpp APPEND PROPERTY COMPILE_DEFINITIONS SYNTHCAT_EXPERIMENTAL_EQ_FIXED=1)
endif()
option(SYNTHCAT_EXPERIMENTAL_EQ_AUTO "Enable automatic EQ experimental bridge" OFF)
if(SYNTHCAT_EXPERIMENTAL_EQ_AUTO)
    set_property(SOURCE Source/PluginProcessor.cpp APPEND PROPERTY COMPILE_DEFINITIONS SYNTHCAT_EXPERIMENTAL_EQ_AUTO=1)
endif()
# Do not silently select a different factory if multiple previews are requested.
set(eq_variant_count 0)
foreach(eq_option SYNTHCAT_EXPERIMENTAL_EQ SYNTHCAT_EXPERIMENTAL_EQ_FIXED SYNTHCAT_EXPERIMENTAL_EQ_AUTO)
    if(${eq_option})
        math(EXPR eq_variant_count "${eq_variant_count} + 1")
    endif()
endforeach()
if(eq_variant_count GREATER 1)
    message(FATAL_ERROR "Select at most one experimental EQ factory variant")
endif()
find_package(Threads REQUIRED)
# The explicit factory opt-ins preserve default distribution behavior.
set(synthcat_expected_eq_count 0)
if(SYNTHCAT_EXPERIMENTAL_EQ_AUTO)
    set(synthcat_expected_eq_count 849)
elseif(SYNTHCAT_EXPERIMENTAL_EQ_FIXED)
    set(synthcat_expected_eq_count 823)
elseif(SYNTHCAT_EXPERIMENTAL_EQ)
    set(synthcat_expected_eq_count 482)
endif()

# ------------------------------------------------------------------ JUCE
# Prevent an accidental upgrade when a local checkout overrides FetchContent.
function(synthcat_check_local_juce directory)
    set(header "${directory}/modules/juce_core/system/juce_StandardHeader.h")
    if(NOT EXISTS "${header}")
        message(FATAL_ERROR "JUCE source tree missing expected version header: ${header}")
    endif()
    file(READ "${header}" juce_header)
    foreach(part IN ITEMS MAJOR_VERSION MINOR_VERSION BUILDNUMBER)
        string(REGEX MATCH "#[ \t]*define[ \t]+JUCE_${part}[ \t]+([0-9]+)" match "${juce_header}")
        if(NOT match)
            message(FATAL_ERROR "Cannot determine JUCE ${part} in ${header}")
        endif()
        set(juce_${part} "${CMAKE_MATCH_1}")
    endforeach()
    set(local_version "${juce_MAJOR_VERSION}.${juce_MINOR_VERSION}.${juce_BUILDNUMBER}")
    if(NOT local_version STREQUAL "8.0.8")
        message(FATAL_ERROR "SMT requires JUCE 8.0.8, found ${local_version} in ${directory}")
    endif()
endfunction()
if(SYNTHCAT_JUCE_DIR)
    synthcat_check_local_juce("${SYNTHCAT_JUCE_DIR}")
    add_subdirectory("${SYNTHCAT_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    synthcat_check_local_juce("${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
    add_subdirectory(third_party/JUCE JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.8
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(SYNTHCAT_BUILD_VST3)
    include(cmake/GuardVST3HostMenu.cmake)
    synthcat_guard_vst3_host_menu()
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
juce_add_binary_data(SynthCatAssets SOURCES Source/Resources/synthcat_logo.png Source/Resources/fineq_logo.png)
set_target_properties(SynthCatAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ------------------------------------------------------------------ sources
set(SYNTHCAT_SOURCES
    Source/PluginProcessor.cpp
    Source/DSP/EQ/EQHostParameters.cpp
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

# Refresh revision at build time (including incremental builds after git pull).
# Only the editor translation unit consumes the generated header.
find_package(Git QUIET)
set(revision_header "${CMAKE_CURRENT_BINARY_DIR}/generated/SynthCatBuildRevision.h")
add_custom_target(SynthCatBuildRevision
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DOUTPUT_HEADER=${revision_header}" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildRevision.cmake"
    BYPRODUCTS "${revision_header}" VERBATIM)
add_dependencies(SynthCatMasteringToolkit SynthCatBuildRevision)
target_include_directories(SynthCatMasteringToolkit PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Visible preview identification only; the VST3 identity and project version stay unchanged.
set(synthcat_release_suffix "")
if(SYNTHCAT_EXPERIMENTAL_EQ_AUTO)
    set(synthcat_release_suffix "-EQ Preview")
elseif(SYNTHCAT_EXPERIMENTAL_EQ_FIXED)
    set(synthcat_release_suffix "-EQ Fixed Preview")
elseif(SYNTHCAT_EXPERIMENTAL_EQ)
    set(synthcat_release_suffix "-EQ Legacy Preview")
endif()
target_compile_definitions(SynthCatMasteringToolkit PRIVATE SYNTHCAT_RELEASE_SUFFIX="${synthcat_release_suffix}")

target_compile_definitions(SynthCatMasteringToolkit PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(SynthCatMasteringToolkit
    PRIVATE
        SynthCatAssets
        Threads::Threads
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
