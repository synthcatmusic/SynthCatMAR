# Automated DSP / processor tests (JUCE UnitTest framework, no external dependencies).
juce_add_console_app(SynthCatTests PRODUCT_NAME "SynthCatTests")
# Use the same JUCE application mode as the linked plugin shared code.
get_target_property(synthcat_test_definitions SynthCatTests COMPILE_DEFINITIONS)
list(REMOVE_ITEM synthcat_test_definitions JUCE_STANDALONE_APPLICATION=1)
set_property(TARGET SynthCatTests PROPERTY COMPILE_DEFINITIONS "${synthcat_test_definitions}")

target_sources(SynthCatTests PRIVATE
    Main.cpp
    PluginBenchmark.cpp
    InstanceBenchmark.cpp
    AnalysisCoreTests.cpp
    AnalysisCaptureTests.cpp
    AnalysisWorkerTests.cpp
    AnalysisFrameTransferTests.cpp
    AnalysisDisplayTests.cpp
    ScopeHistoryTests.cpp
    MonitorMatrixTests.cpp
    SaturationCoreTests.cpp
    SaturationOversamplingTests.cpp
    SaturationControlsTests.cpp
    SaturationCompensationTests.cpp
    SaturationEngineTests.cpp
    SaturationProcessorTests.cpp
    LimiterModuleTests.cpp
    LimiterProcessorTests.cpp
    CompressorProcessorTests.cpp
    CompressorSidechainTests.cpp
    TransientShaperProcessorTests.cpp
    ThreeBandProcessorTests.cpp
    ThreeBandHistoryTests.cpp
    AnalysisProcessorTests.cpp
    AllocationTracker.cpp
    RunnerPolicy.cpp
    RunnerPolicyTests.cpp
    ProcessorSmokeTests.cpp
    ChainTests.cpp
    SidechainIntegrationTests.cpp
    EQHostIntegrationTests.cpp
    EQFixedHostIntegrationTests.cpp
    EQFixedControlsChainTests.cpp
    EQAutomaticHostIntegrationTests.cpp
    EQFixedLatencyIntegrationTests.cpp
    EQLiveFixedLatencyChainTests.cpp
    EQInteractiveMinimumChainTests.cpp
    EQInteractiveHybridChainTests.cpp
    EQAutomaticChainTests.cpp
    EQPanelRenderTests.cpp
    MARHistoryTests.cpp
    FineQBandAuditionTests.cpp
    FineQSpectrumGrabTests.cpp
    FineQSketchTests.cpp
    FineQMatchIntegrationTests.cpp
    EQPresetManagerTests.cpp
    FineQBandModelTests.cpp
    EQIdentityTests.cpp
    StateTests.cpp
    LoudnessMeterTests.cpp
    IntegratedLoudnessGateTests.cpp
    TruePeakTests.cpp
    MeteringEngineTests.cpp
    MeteringProcessorTests.cpp
    EditorRenderTests.cpp
    SignalChainEditorTests.cpp
    EbuOfficialFilesTests.cpp)

target_include_directories(SynthCatTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(SynthCatTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_UNIT_TESTS=1
    SYNTHCAT_EXPECTED_FACTORY_MODE=${multiband_mode}
    SYNTHCAT_EXPECTED_EQ_COUNT=${synthcat_expected_eq_count})

target_link_libraries(SynthCatTests PRIVATE
    SynthCatMasteringToolkit
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

if(WIN32)
    target_link_libraries(SynthCatTests PRIVATE Psapi)
endif()

# Allocation tracking strategy is selected in AllocationTracker.cpp per platform.
# Linux/glibc: wrap malloc-family calls at link time (GNU ld).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(SynthCatTests PRIVATE
        -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free)
endif()

add_test(NAME SynthCatTests COMMAND SynthCatTests)
