cmake_minimum_required(VERSION 3.16)
project(MARCompressorReference LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()
find_package(Threads REQUIRED)
get_filename_component(MAR_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(known_tests
    CompressorCoreStandalone
    StereoCompressorStandalone
    CompressorMixStandalone
    CompressorAutomationStandalone
    CompressorBlockStandalone
    CompressorPresetsStandalone
    CompressorHistoryStandalone
    CompressorHistoryCacheStandalone
    CompressorGraphEditStandalone
    CompressorDetectorTelemetryStandalone
    CompressorSidechainFilterStandalone
    CompressorFilteredKeyStandalone
    CompressorAdaptiveReleaseStandalone
    CompressorAutoReleaseIntegrationStandalone
    CompressorLookaheadStandalone
    CompressorLookaheadIntegrationStandalone
    CompressorLookaheadPolicyStandalone
    CompressorStylesStandalone
    CompressorStyleHostModelStandalone
    CompressorModernizationHStandalone
    CompressorDetectorSourceAudit)
set(MAR_COMPRESSOR_TESTS "${known_tests}" CACHE STRING "Semicolon-separated subset of compressor reference tests")
option(MAR_COMPRESSOR_SANITIZERS "Enable ASan/UBSan (GCC or Clang)" OFF)
if(MAR_COMPRESSOR_SANITIZERS AND (MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang"))
    message(FATAL_ERROR "ASan/UBSan configuration requires GCC or Clang without MSVC frontend")
endif()
foreach(name IN LISTS MAR_COMPRESSOR_TESTS)
    if(NOT name IN_LIST known_tests)
        message(FATAL_ERROR "Unknown compressor reference test: ${name}")
    endif()
    if(name STREQUAL "CompressorDetectorSourceAudit")
        add_executable(${name} "${MAR_ROOT}/tools/reference/sidechain/${name}.cpp")
    else()
        add_executable(${name} "${MAR_ROOT}/tools/reference/${name}.cpp")
    endif()
    target_include_directories(${name} PRIVATE "${MAR_ROOT}" "${MAR_ROOT}/Source")
    target_link_libraries(${name} PRIVATE Threads::Threads)
    # Keep assert-based tests active in Release, and preserve DSP rounding.
    if(MSVC)
        target_compile_options(${name} PRIVATE /UNDEBUG /fp:precise)
    else()
        target_compile_options(${name} PRIVATE -UNDEBUG -ffp-contract=off)
        if(MAR_COMPRESSOR_SANITIZERS)
            target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${name} PRIVATE -fsanitize=address,undefined)
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                target_compile_options(${name} PRIVATE -fno-pie)
                target_link_options(${name} PRIVATE -no-pie)
            endif()
        endif()
    endif()
    if(name STREQUAL "CompressorHistoryCacheStandalone")
        add_test(NAME ${name} COMMAND ${name} --verify-only)
    else()
        add_test(NAME ${name} COMMAND ${name})
    endif()
    set_tests_properties(${name} PROPERTIES TIMEOUT 180)
endforeach()
