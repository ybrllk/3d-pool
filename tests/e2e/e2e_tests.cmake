# =============================================================================
# E2E 4-Tier Catch2 Test Suites & Standalone AI Soak Tester
# Optional include from root CMakeLists.txt (exclusive E2E Track ownership).
# =============================================================================

if(CMAKE_CROSSCOMPILING)
    message(STATUS "[e2e_tests] Cross-compiling detected; skipping host E2E test targets.")
    return()
endif()

option(POOL_BUILD_E2E_TESTS "Build E2E 4-tier test suites and AI soak tester" ON)
if(NOT POOL_BUILD_E2E_TESTS)
    message(STATUS "[e2e_tests] POOL_BUILD_E2E_TESTS is OFF; skipping E2E test targets.")
    return()
endif()

# Auto-detect core static library target (prefer pool_core, fallback snooker_core)
if(TARGET pool_core)
    set(_POOL_E2E_CORE_TARGET pool_core)
elseif(TARGET snooker_core)
    set(_POOL_E2E_CORE_TARGET snooker_core)
else()
    message(STATUS "[e2e_tests] Neither pool_core nor snooker_core target exists; skipping E2E test targets.")
    return()
endif()

get_filename_component(_POOL_E2E_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_POOL_E2E_CORE_DIR "${_POOL_E2E_ROOT}/src/core")

# Detect M1 contract readiness (JOY Q8 TableSpec presets + 1/240s kFixedDt physics)
set(_POOL_E2E_HAS_M1 OFF)
if(EXISTS "${_POOL_E2E_CORE_DIR}/types.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/table_geometry.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/physics_solver.hpp")
    file(READ "${_POOL_E2E_CORE_DIR}/types.hpp" _POOL_E2E_TYPES_CONTENT)
    file(READ "${_POOL_E2E_CORE_DIR}/physics_solver.hpp" _POOL_E2E_PHYS_CONTENT)
    string(FIND "${_POOL_E2E_TYPES_CONTENT}" "joyQ8Heyball" _POOL_E2E_HAS_JOYQ8)
    string(FIND "${_POOL_E2E_PHYS_CONTENT}" "kFixedDt" _POOL_E2E_HAS_FIXEDDT)
    if(NOT _POOL_E2E_HAS_JOYQ8 EQUAL -1 AND NOT _POOL_E2E_HAS_FIXEDDT EQUAL -1)
        set(_POOL_E2E_HAS_M1 ON)
    endif()
endif()

# Detect M2 contract readiness (multi-mode rulesets, AI, replay, match controller)
set(_POOL_E2E_HAS_M2 OFF)
if(EXISTS "${_POOL_E2E_CORE_DIR}/ruleset.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/heyball_rules.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/nineball_rules.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/snooker_rules.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/ai_player.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/replay_recorder.hpp"
   AND EXISTS "${_POOL_E2E_CORE_DIR}/match_controller.hpp")
    set(_POOL_E2E_HAS_M2 ON)
endif()

if(NOT _POOL_E2E_HAS_M1)
    message(STATUS "[e2e_tests] M1 core contracts (joyQ8Heyball / kFixedDt) not yet present; deferring E2E targets.")
    return()
endif()

enable_testing()
include(CTest)
include(Catch OPTIONAL)

function(_pool_e2e_configure_target target_name)
    target_compile_features(${target_name} PRIVATE cxx_std_20)
    set_target_properties(${target_name} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    target_include_directories(${target_name} PRIVATE "${_POOL_E2E_ROOT}/src")
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /fp:precise)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

function(_pool_e2e_register_catch_target target_name source_file tier_label m2_def_expr)
    set(_src_path "${CMAKE_CURRENT_LIST_DIR}/${source_file}")
    if(NOT EXISTS "${_src_path}")
        message(WARNING "[e2e_tests] Missing source file ${_src_path}; skipping ${target_name}.")
        return()
    endif()

    add_executable(${target_name} "${_src_path}")
    _pool_e2e_configure_target(${target_name})
    target_link_libraries(${target_name} PRIVATE ${_POOL_E2E_CORE_TARGET} Catch2::Catch2WithMain)
    target_compile_definitions(${target_name} PRIVATE
        E2E_HAS_M1=1
        E2E_HAS_M2=${m2_def_expr}
    )

    if(COMMAND catch_discover_tests)
        catch_discover_tests(${target_name}
            TEST_PREFIX "${target_name}::"
            PROPERTIES
                LABELS "e2e;${tier_label}"
                TIMEOUT 180
        )
    else()
        add_test(NAME ${target_name} COMMAND ${target_name})
        set_tests_properties(${target_name} PROPERTIES
            LABELS "e2e;${tier_label}"
            TIMEOUT 180
        )
    endif()
endfunction()

# Register Catch2-based Tiers 1-4
if(TARGET Catch2::Catch2WithMain)
    _pool_e2e_register_catch_target(e2e_tier1_features     tier1_features.cpp     tier1 "$<BOOL:${_POOL_E2E_HAS_M2}>")
    _pool_e2e_register_catch_target(e2e_tier2_boundaries   tier2_boundaries.cpp   tier2 "$<BOOL:${_POOL_E2E_HAS_M2}>")
    _pool_e2e_register_catch_target(e2e_tier3_combinations tier3_combinations.cpp tier3 "$<BOOL:${_POOL_E2E_HAS_M2}>")

    if(_POOL_E2E_HAS_M2)
        _pool_e2e_register_catch_target(e2e_tier4_workloads tier4_workloads.cpp tier4 1)
    else()
        message(STATUS "[e2e_tests] M2 headers not yet present; deferring e2e_tier4_workloads.")
    endif()
else()
    message(WARNING "[e2e_tests] Catch2::Catch2WithMain target not found; skipping Catch2 E2E Tiers 1-4.")
endif()

# Register standalone headless AI-vs-AI soak tester (links core library only, zero Catch2)
if(_POOL_E2E_HAS_M1 AND _POOL_E2E_HAS_M2)
    set(_soak_src "${CMAKE_CURRENT_LIST_DIR}/soak_tester.cpp")
    if(EXISTS "${_soak_src}")
        add_executable(pool_soak_test "${_soak_src}")
        _pool_e2e_configure_target(pool_soak_test)
        target_link_libraries(pool_soak_test PRIVATE ${_POOL_E2E_CORE_TARGET})
        target_compile_definitions(pool_soak_test PRIVATE E2E_HAS_M1=1 E2E_HAS_M2=1)

        add_test(NAME pool_soak_test COMMAND pool_soak_test --racks 5 --seed 42)
        set_tests_properties(pool_soak_test PROPERTIES
            LABELS "e2e;soak"
            TIMEOUT 300
        )
    else()
        message(WARNING "[e2e_tests] Missing ${_soak_src}; skipping pool_soak_test.")
    endif()
else()
    message(STATUS "[e2e_tests] M2 headers not yet present; deferring pool_soak_test.")
endif()

message(STATUS "[e2e_tests] Configured E2E suites (core=${_POOL_E2E_CORE_TARGET}, M1=${_POOL_E2E_HAS_M1}, M2=${_POOL_E2E_HAS_M2}).")
