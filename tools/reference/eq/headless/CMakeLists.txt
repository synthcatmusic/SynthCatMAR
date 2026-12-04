cmake_minimum_required(VERSION 3.22)
project(SynthCatEQHeadless LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(SYNTHCAT_EQ_HEADLESS_FORCE_SCALAR "Exercise portable scalar fallback instead of SSE2" OFF)
find_package(Threads REQUIRED)
enable_testing()
get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
# Each source is an independent executable. No JUCE, graphics, download or plugin wrapper.
foreach(name IN ITEMS audit_b_test audit_c_restore_test automatic_host_controls_test
    eq_capture_lifecycle_test eq_display_test eq_graph_invalidation_test eq_graph_test
    eq_inspector_test eq_programme_allocation eq_programme_test fixed_host_controls_test
    host_bridge_allocation_test host_hybrid_bridge_test
    fineq_band_model_test fineq_graph_interaction_test fineq_group_drag_test
    fineq_viewport_test fineq_spectral_envelope_test fineq_spectral_node_mapping_test
    fineq_unified_host_test fineq_spectral_edit_test factory_library_b_smoke fineq_factory_spectral_test fineq_factory_dynamic_test
    fineq_spectral_rt_test fineq_shared_detector_test fineq_spectral_timing_test fineq_spectral_mask_test fineq_spectral_depth_test fineq_spectral_continuity_test fineq_layout_test fineq_island_test fineq_context_island_test fineq_vertical_range_test fineq_curve_geometry_test fineq_dynamic_curve_test fineq_spectral_detail_test fineq_spectral_trace_test fineq_island_controls_test fineq_effective_response_test fineq_spectral_range_test fineq_analyzer_view_test fineq_inspector_context_test fineq_render_profiler_test fineq_mixed_performance_test fineq_edit_history_test mar_parameter_timeline_test fineq_band_audition_test fineq_audition_regions_test fineq_spectrum_grab_test fineq_grab_drag_test fineq_sketch_test fineq_sketch_session_test fineq_prepared_geometry_test fineq_live_display_test fineq_control_response_test fineq_transition_coalescing_test fineq_dormant_edits_test fineq_mixed_dynamic_controls_test fineq_dynamic_geometry_test fineq_static_gain_transition_test fineq_mixed_static_controls_test fineq_hybrid_local_edits_test fineq_hybrid_local_updates_test fineq_hybrid_automation_test fineq_hybrid_host_edits_test fineq_neutral_warmup_test fineq_state_replay_test fineq_async_state_replay_test fineq_block_state_replay_test fineq_block_replay_handoff_test fineq_replay_cascade_test fineq_hybrid_dormant_test fineq_match_test fineq_match_capture_test fineq_match_bridge_test fineq_match_session_test fineq_autogain_test fineq_autogain_transport_test)
    add_executable(${name} "../${name}.cpp")
    target_include_directories(${name} PRIVATE "${repo}" "${repo}/Source" "${repo}/Source/GUI/Modules")
    target_link_libraries(${name} PRIVATE Threads::Threads)
    if(SYNTHCAT_EQ_HEADLESS_FORCE_SCALAR)
        target_compile_definitions(${name} PRIVATE SMT_EQ_FORCE_SCALAR=1)
    endif()
    if(MSVC)
        target_compile_options(${name} PRIVATE /fp:precise)
        # Test harnesses may hold several large independent DSP objects on stack.
        # This is not a change to the plugin or host stack size.
        target_link_options(${name} PRIVATE /STACK:8388608)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${name} PRIVATE -ffp-contract=off)
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 180)
endforeach()
