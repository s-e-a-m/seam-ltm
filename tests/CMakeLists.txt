# SEAM-LTM unit tests (doctest; SDK-free DSP cores, except seam_state_test
# which links the SDK base/common layers to test the IBStream decode rule)

# seam_hub_state_test spawns std::thread for its seqlock hammer/churn stress
# tests. Links fine without this on macOS/libc++ (pthread is pulled in
# transitively), but not on Linux, which this suite also targets
# (linuxmain.cpp exists in the plugin CMake files) — find and link it
# explicitly rather than relying on a platform-specific transitive link.
find_package(Threads REQUIRED)

add_executable(seam_tests
    smoke_test.cpp
)
target_include_directories(seam_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_features(seam_tests PRIVATE cxx_std_17)
add_test(NAME seam_tests COMMAND seam_tests)

add_executable(x2uhj_dsp_test
    x2uhj_dsp_test.cpp
)
target_include_directories(x2uhj_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/x2uhj/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(x2uhj_dsp_test PRIVATE cxx_std_17)
add_test(NAME x2uhj_dsp_test COMMAND x2uhj_dsp_test)

add_executable(abmodulex_dsp_test
    abmodulex_dsp_test.cpp
)
target_include_directories(abmodulex_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/abmodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(abmodulex_dsp_test PRIVATE cxx_std_17)
add_test(NAME abmodulex_dsp_test COMMAND abmodulex_dsp_test)

# seam-host's SDK-free parts (signals, WAV writer, scenario parser): built
# from their sources directly, so they are tested on every platform.
add_executable(seam_host_units_test
    seam_host_units_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../tools/seam-host/source/signals.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../tools/seam-host/source/wav.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../tools/seam-host/source/scenario.cpp
)
target_include_directories(seam_host_units_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../tools/seam-host/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/multipink/source
)
target_compile_features(seam_host_units_test PRIVATE cxx_std_17)
add_test(NAME seam_host_units_test COMMAND seam_host_units_test)

add_executable(seam_quadrature_test
    seam_quadrature_test.cpp
)
target_include_directories(seam_quadrature_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_quadrature_test PRIVATE cxx_std_17)
add_test(NAME seam_quadrature_test COMMAND seam_quadrature_test)

add_executable(hilbert_dsp_test
    hilbert_dsp_test.cpp
)
target_include_directories(hilbert_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/hilbert/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(hilbert_dsp_test PRIVATE cxx_std_17)
add_test(NAME hilbert_dsp_test COMMAND hilbert_dsp_test)

add_executable(seam_airabsorption_test
    seam_airabsorption_test.cpp
)
target_include_directories(seam_airabsorption_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_airabsorption_test PRIVATE cxx_std_17)
add_test(NAME seam_airabsorption_test COMMAND seam_airabsorption_test)

add_executable(lr2xhgr_dsp_test
    lr2xhgr_dsp_test.cpp
)
target_include_directories(lr2xhgr_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lr2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/m2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(lr2xhgr_dsp_test PRIVATE cxx_std_17)
add_test(NAME lr2xhgr_dsp_test COMMAND lr2xhgr_dsp_test)

add_executable(lr2xhgr_state_test lr2xhgr_state_test.cpp)
target_include_directories(lr2xhgr_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lr2xhgr/source
)
target_compile_features(lr2xhgr_state_test PRIVATE cxx_std_17)
add_test(NAME lr2xhgr_state_test COMMAND lr2xhgr_state_test)

add_executable(m2xhgr_dsp_test
    m2xhgr_dsp_test.cpp
)
target_include_directories(m2xhgr_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/m2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(m2xhgr_dsp_test PRIVATE cxx_std_17)
add_test(NAME m2xhgr_dsp_test COMMAND m2xhgr_dsp_test)

add_executable(bamodulex_dsp_test
    bamodulex_dsp_test.cpp
)
target_include_directories(bamodulex_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
)
target_compile_features(bamodulex_dsp_test PRIVATE cxx_std_17)
add_test(NAME bamodulex_dsp_test COMMAND bamodulex_dsp_test)

add_executable(bastooge_dsp_test
    bastooge_dsp_test.cpp
)
target_include_directories(bastooge_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bastooge/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
)
target_compile_features(bastooge_dsp_test PRIVATE cxx_std_17)
add_test(NAME bastooge_dsp_test COMMAND bastooge_dsp_test)

add_executable(seam_decoder_test seam_decoder_test.cpp)
target_include_directories(seam_decoder_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bastooge/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
)
target_compile_features(seam_decoder_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_test COMMAND seam_decoder_test)

add_executable(seam_decoder_flat_test seam_decoder_flat_test.cpp)
target_include_directories(seam_decoder_flat_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_decoder_flat_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_flat_test COMMAND seam_decoder_flat_test)

add_executable(pd_m2xhgr_engine_test
    pd_m2xhgr_engine_test.cpp
)
target_include_directories(pd_m2xhgr_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../pd
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/m2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(pd_m2xhgr_engine_test PRIVATE cxx_std_17)
add_test(NAME pd_m2xhgr_engine_test COMMAND pd_m2xhgr_engine_test)

add_executable(pd_lr2xhgr_engine_test
    pd_lr2xhgr_engine_test.cpp
)
target_include_directories(pd_lr2xhgr_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../pd
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lr2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/m2xhgr/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(pd_lr2xhgr_engine_test PRIVATE cxx_std_17)
add_test(NAME pd_lr2xhgr_engine_test COMMAND pd_lr2xhgr_engine_test)

add_executable(pd_bamodulex_engine_test
    pd_bamodulex_engine_test.cpp
)
target_include_directories(pd_bamodulex_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../pd
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
)
target_compile_features(pd_bamodulex_engine_test PRIVATE cxx_std_17)
add_test(NAME pd_bamodulex_engine_test COMMAND pd_bamodulex_engine_test)

add_executable(pd_multipink_engine_test
    pd_multipink_engine_test.cpp
)
target_include_directories(pd_multipink_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../pd
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/multipink/source
)
target_compile_features(pd_multipink_engine_test PRIVATE cxx_std_17)
add_test(NAME pd_multipink_engine_test COMMAND pd_multipink_engine_test)

add_executable(ltburst_dsp_test
    ltburst_dsp_test.cpp
)
target_include_directories(ltburst_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/ltburst/source
)
target_compile_features(ltburst_dsp_test PRIVATE cxx_std_17)
add_test(NAME ltburst_dsp_test COMMAND ltburst_dsp_test)

add_executable(ltglide_dsp_test
    ltglide_dsp_test.cpp
)
target_include_directories(ltglide_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/ltglide/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(ltglide_dsp_test PRIVATE cxx_std_17)
add_test(NAME ltglide_dsp_test COMMAND ltglide_dsp_test)

add_executable(seam_meter_test
    seam_meter_test.cpp
)
target_include_directories(seam_meter_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_meter_test PRIVATE cxx_std_17)
add_test(NAME seam_meter_test COMMAND seam_meter_test)

add_executable(dslar_dsp_test
    dslar_dsp_test.cpp
)
target_include_directories(dslar_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/dslar/source
)
target_compile_features(dslar_dsp_test PRIVATE cxx_std_17)
add_test(NAME dslar_dsp_test COMMAND dslar_dsp_test)

add_executable(seam_fft_test
    seam_fft_test.cpp
)
target_include_directories(seam_fft_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_fft_test PRIVATE cxx_std_17)
add_test(NAME seam_fft_test COMMAND seam_fft_test)

add_executable(seam_spectrum_test
    seam_spectrum_test.cpp
)
target_include_directories(seam_spectrum_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_spectrum_test PRIVATE cxx_std_17)
add_test(NAME seam_spectrum_test COMMAND seam_spectrum_test)

add_executable(seam_rotation_test
    seam_rotation_test.cpp
)
target_include_directories(seam_rotation_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_rotation_test PRIVATE cxx_std_17)
add_test(NAME seam_rotation_test COMMAND seam_rotation_test)

add_executable(grappolo_dsp_test
    grappolo_dsp_test.cpp
)
target_include_directories(grappolo_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/grappolo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(grappolo_dsp_test PRIVATE cxx_std_17)
# Minutes of eight-channel audio: optimised even in Debug, or it takes 34 s.
if(NOT MSVC)
    target_compile_options(grappolo_dsp_test PRIVATE -O2)
endif()
add_test(NAME grappolo_dsp_test COMMAND grappolo_dsp_test)

add_executable(grappolo_view_test
    grappolo_view_test.cpp
)
target_include_directories(grappolo_view_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/grappolo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(grappolo_view_test PRIVATE cxx_std_17)
add_test(NAME grappolo_view_test COMMAND grappolo_view_test)

add_executable(grappolo_export_test grappolo_export_test.cpp)
target_include_directories(grappolo_export_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/grappolo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(grappolo_export_test PRIVATE cxx_std_17)
add_test(NAME grappolo_export_test COMMAND grappolo_export_test)

add_executable(grappolo_state_test grappolo_state_test.cpp)
target_include_directories(grappolo_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/grappolo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(grappolo_state_test PRIVATE cxx_std_17)
add_test(NAME grappolo_state_test COMMAND grappolo_state_test)

add_executable(strx_dsp_test
    strx_dsp_test.cpp
)
target_include_directories(strx_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(strx_dsp_test PRIVATE cxx_std_17)
add_test(NAME strx_dsp_test COMMAND strx_dsp_test)

add_executable(strx_hub_digest_test
    strx_hub_digest_test.cpp
)
target_include_directories(strx_hub_digest_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(strx_hub_digest_test PRIVATE cxx_std_17)
add_test(NAME strx_hub_digest_test COMMAND strx_hub_digest_test)

# The band table strx proposes on the hub (plan 4).
add_executable(strx_proposal_test strx_proposal_test.cpp)
target_include_directories(strx_proposal_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(strx_proposal_test PRIVATE cxx_std_17)
add_test(NAME strx_proposal_test COMMAND strx_proposal_test)

add_executable(lessness_view_test
    lessness_view_test.cpp
)
target_include_directories(lessness_view_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lessness/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(lessness_view_test PRIVATE cxx_std_17)
add_test(NAME lessness_view_test COMMAND lessness_view_test)

# The pass-through and the bus rule live in lessness_processor.h, beside the
# class that uses them; SEAM_LESSNESS_PURE keeps the header's SDK half out, so
# the test needs neither the SDK nor VSTGUI.
add_executable(lessness_passthrough_test
    lessness_passthrough_test.cpp
)
target_include_directories(lessness_passthrough_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lessness/source
)
target_compile_definitions(lessness_passthrough_test PRIVATE SEAM_LESSNESS_PURE=1)
target_compile_features(lessness_passthrough_test PRIVATE cxx_std_17)
add_test(NAME lessness_passthrough_test COMMAND lessness_passthrough_test)

add_executable(addelay_dsp_test
    addelay_dsp_test.cpp
)
target_include_directories(addelay_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/addelay/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(addelay_dsp_test PRIVATE cxx_std_17)
add_test(NAME addelay_dsp_test COMMAND addelay_dsp_test)

# ─── UI standard lint (see doc/style/ui-style.md) ────────────────────────────
# Two tests: the lint's own rule tests, then the lint over all plugins.
# Python3 is optional — on a machine without it the tests are skipped rather
# than failing the build, since no plugin needs Python to compile.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME uidesc_lint_selftest
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/../tools/test_check_uidesc.py)
    add_test(NAME uidesc_lint
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/../tools/check-uidesc.py)

    # The fit's Python reference (plan 4), standard library only.
    add_test(NAME seam_fit_py_test
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/../tools/test_seam_fit.py)

    # The hub sheet grammar's parser against the golden sheet.
    add_test(NAME hub_sheet_golden
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/../tools/hub-sheet.py
                     --check ${CMAKE_CURRENT_SOURCE_DIR}/ref/hub-sheet-golden.txt)

    # The sheet the writer really wrote, read back by the same parser:
    # seam_hub_writer_test ("lines from four threads are never interleaved")
    # leaves its one sheet in hub-sheet-roundtrip/ (the hub_sheet fixture),
    # and --check-dir checks the single *-seam-sheet.txt found there.
    add_test(NAME hub_sheet_roundtrip
             COMMAND ${Python3_EXECUTABLE}
                     ${CMAKE_CURRENT_SOURCE_DIR}/../tools/hub-sheet.py
                     --check-dir ${CMAKE_BINARY_DIR}/hub-sheet-roundtrip)
    set_tests_properties(hub_sheet_roundtrip PROPERTIES FIXTURES_REQUIRED hub_sheet)

    # ─── seam-check-report.py: the check report (numpy + matplotlib) ───────
    # Runs only where the project's .venv has them (requirements.txt): the
    # rest of tools/ is standard-library only, and so is a fresh clone.
    set(_venv_py ${CMAKE_SOURCE_DIR}/.venv/bin/python)
    if(EXISTS ${_venv_py})
        execute_process(COMMAND ${_venv_py} -c "import numpy, matplotlib"
                        RESULT_VARIABLE _venv_ok OUTPUT_QUIET ERROR_QUIET)
        if(_venv_ok EQUAL 0)
            add_test(NAME seam_check_report_test
                     COMMAND ${_venv_py} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/test_seam_check_report.py)
        endif()
    endif()

    # ─── seam-host, the suite's command-line host (tools/seam-host) ─────────
    # Loads real bundles of this tree, so it exists only where plugins build.
    if(APPLE AND SEAM_BUILD_PLUGINS AND TARGET seam-host)
        foreach(_p sdmx hilbert ltglide)
            get_target_property(_pkg_${_p} ${_p} SMTG_PLUGIN_PACKAGE_PATH)
        endforeach()
        add_test(NAME seam_host_test
                 COMMAND ${Python3_EXECUTABLE}
                         ${CMAKE_CURRENT_SOURCE_DIR}/../tools/test_seam_host.py
                         $<TARGET_FILE:seam-host>
                         --sdmx ${_pkg_sdmx}
                         --hilbert ${_pkg_hilbert}
                         --hilbert-uidesc ${CMAKE_SOURCE_DIR}/plugins/hilbert/resource/hilbert.uidesc
                         --hub-member ${_pkg_ltglide}
                         --doc-dir ${CMAKE_SOURCE_DIR}/doc
                         --hub-dylib $<TARGET_FILE:seam_hub>)

        # The host core on the same bundles: module, instances, process,
        # state. Hub members' sheets go to the build tree (the conf below).
        file(WRITE ${CMAKE_BINARY_DIR}/seam-host-core-hub.conf
             "sheet-folder=${CMAKE_BINARY_DIR}/seam-host-core-sheets\n")
        add_executable(seam_host_core_test seam_host_core_test.cpp)
        target_include_directories(seam_host_core_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(seam_host_core_test PRIVATE seam_host_core)
        add_test(NAME seam_host_core_test COMMAND seam_host_core_test)
        set_tests_properties(seam_host_core_test PROPERTIES ENVIRONMENT
            "SEAM_HOST_SDMX=${_pkg_sdmx};SEAM_HOST_HILBERT=${_pkg_hilbert};SEAM_HOST_LTGLIDE=${_pkg_ltglide};SEAM_HUB_CONF=${CMAKE_BINARY_DIR}/seam-host-core-hub.conf;SEAM_HUB_PATH=$<TARGET_FILE:seam_hub>")

        # seam-host check: the gate of the standard matrix, one test per
        # plugin of the suite (tools/seam-host/scenarios, --gate). Heavy: the
        # matrix runs every scenario that carries an `expect`. Hub sheets go
        # to the build tree, as for the validator.
        file(WRITE ${CMAKE_BINARY_DIR}/check-gate-hub.conf
             "sheet-folder=${CMAKE_BINARY_DIR}/check-gate-sheets\n")
        foreach(_p IN LISTS SEAM_PLUGINS)
            get_property(_targets DIRECTORY ${CMAKE_SOURCE_DIR}/plugins/${_p} PROPERTY BUILDSYSTEM_TARGETS)
            foreach(_t IN LISTS _targets)
                get_target_property(_pkg ${_t} SMTG_PLUGIN_PACKAGE_PATH)
                if(NOT _pkg)
                    continue()
                endif()
                add_test(NAME seam_check_${_t}
                         COMMAND seam-host check ${_pkg}
                                 -o ${CMAKE_BINARY_DIR}/check-gate/${_t} --gate)
                set_tests_properties(seam_check_${_t} PROPERTIES
                    LABELS heavy
                    ENVIRONMENT "SEAM_HUB_CONF=${CMAKE_BINARY_DIR}/check-gate-hub.conf;SEAM_HUB_PATH=$<TARGET_FILE:seam_hub>")
            endforeach()
        endforeach()
    endif()

    # ─── Minimum macOS the built binaries declare ────────────────────────────
    # Reads the bundles and the calibration bus as they come out of this build
    # tree, so the thing checked is the artefact a release ships and not the
    # CMake variable that was meant to shape it. See the deployment-target
    # block in the root CMakeLists.txt for what this catches.
    # A tests-only tree (SEAM_BUILD_PLUGINS=OFF) builds no bundle: its
    # VST3/<config> holds whatever an earlier configuration left there, and
    # checking those would judge stale artefacts, not this build.
    if(APPLE)
        if(SEAM_BUILD_PLUGINS)
            set(_minos_bundles ${CMAKE_BINARY_DIR}/VST3/$<CONFIG>)
        else()
            set(_minos_bundles "")
        endif()
        add_test(NAME minos_lint
                 COMMAND ${Python3_EXECUTABLE}
                         ${CMAKE_CURRENT_SOURCE_DIR}/../tools/check-minos.py
                         ${_minos_bundles}
                         $<TARGET_FILE:seam_hub>)
    endif()
else()
    message(STATUS "Python3 not found — uidesc lint tests will not be registered")
endif()

# seam_state_test deliberately links the VST3 SDK base/common layers: the
# unit under test is the suite's IBStream decode rule itself (seam_state.h),
# exercised against SDK MemoryStream blobs including the legacy layouts.
add_executable(seam_state_test
    seam_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(seam_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(seam_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    # CoreFoundation framework needed by base.a's fstring.o (Steinberg SDK)
    # Must be added via target_link_libraries to ensure correct link order
    find_library(CORE_FOUNDATION CoreFoundation)
    target_link_libraries(seam_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(seam_state_test PRIVATE cxx_std_17)
add_test(NAME seam_state_test COMMAND seam_state_test)

add_executable(strx_bands_test
    strx_bands_test.cpp
)
target_include_directories(strx_bands_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(strx_bands_test PRIVATE cxx_std_17)
add_test(NAME strx_bands_test COMMAND strx_bands_test)

add_executable(seam_decoder_analyser_test seam_decoder_analyser_test.cpp)
target_include_directories(seam_decoder_analyser_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_decoder_analyser_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_analyser_test COMMAND seam_decoder_analyser_test)

add_executable(strx_export_test
    strx_export_test.cpp
)
target_include_directories(strx_export_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(strx_export_test PRIVATE cxx_std_17)
add_test(NAME strx_export_test COMMAND strx_export_test)

add_executable(multipink_pink_test
    multipink_pink_test.cpp
)
target_include_directories(multipink_pink_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/multipink/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(multipink_pink_test PRIVATE cxx_std_17)
add_test(NAME multipink_pink_test COMMAND multipink_pink_test)

add_executable(multipink_pink_engine_test
    multipink_pink_engine_test.cpp
)
target_include_directories(multipink_pink_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/multipink/source
)
target_compile_features(multipink_pink_engine_test PRIVATE cxx_std_17)
add_test(NAME multipink_pink_engine_test COMMAND multipink_pink_engine_test)

# SSCDO#2 LMO: the reusable _common headers and the engine, against the Faust
# references in ref/lmo_ref.h (doc/study/sscdo2/lmo-plugin/gen-ref.sh).
add_executable(seam_noise_test seam_noise_test.cpp)
target_include_directories(seam_noise_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_noise_test PRIVATE cxx_std_17)
add_test(NAME seam_noise_test COMMAND seam_noise_test)

add_executable(seam_butterworth_test seam_butterworth_test.cpp)
target_include_directories(seam_butterworth_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_butterworth_test PRIVATE cxx_std_17)
add_test(NAME seam_butterworth_test COMMAND seam_butterworth_test)

add_executable(seam_ramp_test seam_ramp_test.cpp)
target_include_directories(seam_ramp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_ramp_test PRIVATE cxx_std_17)
add_test(NAME seam_ramp_test COMMAND seam_ramp_test)

add_executable(seam_basics_test seam_basics_test.cpp)
target_include_directories(seam_basics_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_basics_test PRIVATE cxx_std_17)
add_test(NAME seam_basics_test COMMAND seam_basics_test)

add_executable(seam_svf_test seam_svf_test.cpp)
target_include_directories(seam_svf_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_svf_test PRIVATE cxx_std_17)
add_test(NAME seam_svf_test COMMAND seam_svf_test)

add_executable(seam_st_test seam_st_test.cpp)
target_include_directories(seam_st_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_st_test PRIVATE cxx_std_17)
add_test(NAME seam_st_test COMMAND seam_st_test)

# The fit of plan 4 (seam_fit.h), checked against the Svf and, from Task 4,
# against the Python reference's cases (tests/ref/seam_fit_ref.h).
add_executable(seam_fit_test seam_fit_test.cpp)
target_include_directories(seam_fit_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_fit_test PRIVATE cxx_std_17)
add_test(NAME seam_fit_test COMMAND seam_fit_test)

add_executable(seam_sections_test seam_sections_test.cpp)
target_include_directories(seam_sections_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_sections_test PRIVATE cxx_std_17)
add_test(NAME seam_sections_test COMMAND seam_sections_test)

foreach(_t seam_piece_test seam_subhp_test)
    add_executable(${_t} ${_t}.cpp)
    target_include_directories(${_t} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    )
    target_compile_features(${_t} PRIVATE cxx_std_17)
    add_test(NAME ${_t} COMMAND ${_t})
endforeach()

add_executable(seam_analyzers_test seam_analyzers_test.cpp)
target_include_directories(seam_analyzers_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_analyzers_test PRIVATE cxx_std_17)
add_test(NAME seam_analyzers_test COMMAND seam_analyzers_test)

add_executable(lmo_dsp_test lmo_dsp_test.cpp)
target_include_directories(lmo_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lmo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(lmo_dsp_test PRIVATE cxx_std_17)
add_test(NAME lmo_dsp_test COMMAND lmo_dsp_test)

add_executable(choir_dsp_test choir_dsp_test.cpp)
target_include_directories(choir_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/choir/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(choir_dsp_test PRIVATE cxx_std_17)
add_test(NAME choir_dsp_test COMMAND choir_dsp_test)

add_executable(choir_params_test choir_params_test.cpp)
target_include_directories(choir_params_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/choir/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(choir_params_test PRIVATE cxx_std_17)
add_test(NAME choir_params_test COMMAND choir_params_test)

add_executable(choir_state_test
    choir_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(choir_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/choir/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(choir_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    target_link_libraries(choir_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(choir_state_test PRIVATE cxx_std_17)
add_test(NAME choir_state_test COMMAND choir_state_test)

add_executable(lmo_params_test lmo_params_test.cpp)
target_include_directories(lmo_params_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/lmo/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(lmo_params_test PRIVATE cxx_std_17)
add_test(NAME lmo_params_test COMMAND lmo_params_test)

# seam_primes.h: the sieve behind sff.np / sma.ms2npsamp (stunedrev, and any
# plugin with prime delays).
add_executable(seam_primes_test seam_primes_test.cpp)
target_include_directories(seam_primes_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_primes_test PRIVATE cxx_std_17)
add_test(NAME seam_primes_test COMMAND seam_primes_test)

# seam_moorer.h: Moorer's all-pass against sjm.apfv; references in
# ref/seam_moorer_ref.h (doc/study/sscdo2/stunedrev-plugin/gen-ref.sh).
add_executable(seam_moorer_test seam_moorer_test.cpp)
target_include_directories(seam_moorer_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_moorer_test PRIVATE cxx_std_17)
add_test(NAME seam_moorer_test COMMAND seam_moorer_test)

# stunedrev: the engine against sdt.stunedrev; references in
# ref/stunedrev_ref.h (doc/study/sscdo2/stunedrev-plugin/gen-ref.sh).
add_executable(stunedrev_dsp_test stunedrev_dsp_test.cpp)
target_include_directories(stunedrev_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/stunedrev/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(stunedrev_dsp_test PRIVATE cxx_std_17)
add_test(NAME stunedrev_dsp_test COMMAND stunedrev_dsp_test)

add_executable(stunedrev_params_test stunedrev_params_test.cpp)
target_include_directories(stunedrev_params_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/stunedrev/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(stunedrev_params_test PRIVATE cxx_std_17)
add_test(NAME stunedrev_params_test COMMAND stunedrev_params_test)

# stunedrev_state_test links the SDK base layers, as seam_state_test does:
# the unit under test is the processor's IBStream codec.
add_executable(stunedrev_state_test
    stunedrev_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(stunedrev_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/stunedrev/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(stunedrev_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    find_library(CORE_FOUNDATION CoreFoundation)
    target_link_libraries(stunedrev_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(stunedrev_state_test PRIVATE cxx_std_17)
add_test(NAME stunedrev_state_test COMMAND stunedrev_state_test)

# seam_delays.h: de.delay for an integer delay (delRM, and any plugin with a
# plain delay line).
add_executable(seam_delays_test seam_delays_test.cpp)
target_include_directories(seam_delays_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_delays_test PRIVATE cxx_std_17)
add_test(NAME seam_delays_test COMMAND seam_delays_test)

# seam_filters.h: sfi.leakyint; references in ref/seam_filters_ref.h
# (doc/study/sscdo2/delrm-plugin/gen-ref.sh).
add_executable(seam_filters_test seam_filters_test.cpp)
target_include_directories(seam_filters_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_filters_test PRIVATE cxx_std_17)
add_test(NAME seam_filters_test COMMAND seam_filters_test)

# seam_compressors.h: co.compressor_mono; references in
# ref/seam_compressors_ref.h (doc/study/sscdo2/delrm-plugin/gen-ref.sh).
add_executable(seam_compressors_test seam_compressors_test.cpp)
target_include_directories(seam_compressors_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_compressors_test PRIVATE cxx_std_17)
add_test(NAME seam_compressors_test COMMAND seam_compressors_test)

# delrm: the engine against sdt.delrm*; references in ref/delrm_ref.h
# (doc/study/sscdo2/delrm-plugin/gen-ref.sh).
add_executable(delrm_dsp_test delrm_dsp_test.cpp)
target_include_directories(delrm_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/delrm/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(delrm_dsp_test PRIVATE cxx_std_17)
add_test(NAME delrm_dsp_test COMMAND delrm_dsp_test)

add_executable(delrm_params_test delrm_params_test.cpp)
target_include_directories(delrm_params_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/delrm/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(delrm_params_test PRIVATE cxx_std_17)
add_test(NAME delrm_params_test COMMAND delrm_params_test)

add_executable(delrm_state_test
    delrm_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(delrm_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/delrm/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(delrm_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    target_link_libraries(delrm_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(delrm_state_test PRIVATE cxx_std_17)
add_test(NAME delrm_state_test COMMAND delrm_state_test)

# delrm_footer.h: the footer's text, which must fit its view at every rate.
add_executable(delrm_footer_test delrm_footer_test.cpp)
target_include_directories(delrm_footer_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/delrm/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(delrm_footer_test PRIVATE cxx_std_17)
add_test(NAME delrm_footer_test COMMAND delrm_footer_test)

# abmodulex: the Tetrahedron menu in the processor's state.
add_executable(abmodulex_state_test
    abmodulex_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(abmodulex_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/abmodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(abmodulex_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    target_link_libraries(abmodulex_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(abmodulex_state_test PRIVATE cxx_std_17)
add_test(NAME abmodulex_state_test COMMAND abmodulex_state_test)

# bastone: parameters, the append-only state and the calibration mailbox.
add_executable(bastone_state_test
    bastone_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(bastone_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bastone/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(bastone_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    target_link_libraries(bastone_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(bastone_state_test PRIVATE cxx_std_17)
add_test(NAME bastone_state_test COMMAND bastone_state_test)

# what a decoder says on the hub, and its readout rows (no SDK).
add_executable(seam_decoder_hub_test seam_decoder_hub_test.cpp)
target_include_directories(seam_decoder_hub_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/strx/source
)
target_compile_features(seam_decoder_hub_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_hub_test COMMAND seam_decoder_hub_test)

# Which tables may feed which calibration block, and the fit's targets (plan 4).
add_executable(seam_decoder_exchange_test seam_decoder_exchange_test.cpp)
target_include_directories(seam_decoder_exchange_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(seam_decoder_exchange_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_exchange_test COMMAND seam_decoder_exchange_test)

# The light of a gesture box: SAVE TABLE, PROPOSE, COMMON, DIFF, IGNORE,
# REFIT, FOLDER, NEW SHEET (doc/style/ui-style.md).
add_executable(seam_gesture_test seam_gesture_test.cpp)
target_include_directories(seam_gesture_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(seam_gesture_test PRIVATE cxx_std_17)
add_test(NAME seam_gesture_test COMMAND seam_gesture_test)

# The decoder's side of the exchange: pending tables, gestures (plan 4).
add_executable(seam_decoder_receiver_test seam_decoder_receiver_test.cpp)
target_include_directories(seam_decoder_receiver_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(seam_decoder_receiver_test PRIVATE cxx_std_17)
add_test(NAME seam_decoder_receiver_test COMMAND seam_decoder_receiver_test)

# bastooge: cut, test and bypass in the processor's state.
add_executable(bastooge_state_test
    bastooge_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(bastooge_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bastooge/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/bamodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(bastooge_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    target_link_libraries(bastooge_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(bastooge_state_test PRIVATE cxx_std_17)
add_test(NAME bastooge_state_test COMMAND bastooge_state_test)

# alogos: scales, grid and delay table against sgs.algrid / sgs.aldel; references in
# ref/alogos_ref.h (doc/study/alogos/gen-ref.sh) and ref/alogos_inphirev_table.h.
add_executable(alogos_dsp_test alogos_dsp_test.cpp)
target_include_directories(alogos_dsp_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/alogos/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(alogos_dsp_test PRIVATE cxx_std_17)
add_test(NAME alogos_dsp_test COMMAND alogos_dsp_test)

# alogos: the engine against sgs.alogos (ref/alogos_ref.h), the change of
# setting, the arena broker, RESET; global new/delete counted on the audio thread.
add_executable(alogos_engine_test alogos_engine_test.cpp)
target_include_directories(alogos_engine_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/alogos/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(alogos_engine_test PRIVATE cxx_std_17)
add_test(NAME alogos_engine_test COMMAND alogos_engine_test)
# It allocates and zeroes tens of GiB in sequence: alone on the machine, and apart from the quick tests.
set_tests_properties(alogos_engine_test PROPERTIES RUN_SERIAL TRUE LABELS heavy)

# alogos: the printed decay with g against the closed form, the INPHIREV figures and the engine.
add_executable(alogos_decay_test alogos_decay_test.cpp)
target_include_directories(alogos_decay_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/alogos/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(alogos_decay_test PRIVATE cxx_std_17)
add_test(NAME alogos_decay_test COMMAND alogos_decay_test)

# alogos: the parameters' ranges and clamps (SDK-free), and the state codec.
add_executable(alogos_params_test alogos_params_test.cpp)
target_include_directories(alogos_params_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/alogos/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
)
target_compile_features(alogos_params_test PRIVATE cxx_std_17)
add_test(NAME alogos_params_test COMMAND alogos_params_test)

add_executable(alogos_state_test
    alogos_state_test.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
)
target_include_directories(alogos_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/alogos/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common
    ${vst3sdk_SOURCE_DIR}
)
target_link_libraries(alogos_state_test PRIVATE base sdk_common pluginterfaces)
if(APPLE)
    find_library(CORE_FOUNDATION CoreFoundation)
    target_link_libraries(alogos_state_test PRIVATE ${CORE_FOUNDATION})
endif()
target_compile_features(alogos_state_test PRIVATE cxx_std_17)
add_test(NAME alogos_state_test COMMAND alogos_state_test)

# Every hub test registers members, and the first register starts a session
# sheet. Without a conf of their own they would write into the operator's
# ~/Documents/SEAM/sheets, so each hub test target gets SEAM_HUB_CONF pointing
# at a conf in the build tree whose folder is in the build tree too.
set(SEAM_HUB_TEST_CONF "${CMAKE_BINARY_DIR}/hub-test/hub.conf")
file(WRITE "${SEAM_HUB_TEST_CONF}" "sheet-folder=${CMAKE_BINARY_DIR}/hub-test/sheets\n")
# The churn case alone writes tens of MB of arrivals and departures there:
# removed after the hub tests that use it, so repeated runs do not pile up.
add_test(NAME hub_test_sheets_clean
         COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/hub-test/sheets")
set_tests_properties(hub_test_sheets_clean PROPERTIES FIXTURES_CLEANUP hub_test_sheets)

# The hub's ABI contract: sizeof pins and the version, against the real dylib.
add_executable(seam_hub_layout_test
    seam_hub_layout_test.cpp
)
target_include_directories(seam_hub_layout_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_link_libraries(seam_hub_layout_test PRIVATE seam_hub)
target_compile_features(seam_hub_layout_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_layout_test COMMAND seam_hub_layout_test)
set_tests_properties(seam_hub_layout_test PROPERTIES ENVIRONMENT "SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF}"
    FIXTURES_REQUIRED hub_test_sheets)

# Members and wait-free states, ported from the earlier bus's tests. Spawns threads
# for the seqlock hammer and churn cases, hence Threads.
add_executable(seam_hub_state_test
    seam_hub_state_test.cpp
)
target_include_directories(seam_hub_state_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_link_libraries(seam_hub_state_test PRIVATE seam_hub Threads::Threads)
target_compile_features(seam_hub_state_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_state_test COMMAND seam_hub_state_test)
set_tests_properties(seam_hub_state_test PROPERTIES ENVIRONMENT "SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF}"
    FIXTURES_REQUIRED hub_test_sheets)

# Proposals and the per-receiver lifecycle.
add_executable(seam_hub_proposal_test
    seam_hub_proposal_test.cpp
)
target_include_directories(seam_hub_proposal_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_link_libraries(seam_hub_proposal_test PRIVATE seam_hub)
target_compile_features(seam_hub_proposal_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_proposal_test COMMAND seam_hub_proposal_test)
set_tests_properties(seam_hub_proposal_test PROPERTIES ENVIRONMENT "SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF}"
    FIXTURES_REQUIRED hub_test_sheets)

# The sheet grammar: pure formatter, nothing to link but doctest.
add_executable(seam_hub_sheet_test
    seam_hub_sheet_test.cpp
)
target_include_directories(seam_hub_sheet_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(seam_hub_sheet_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_sheet_test COMMAND seam_hub_sheet_test)

# The fold of a host's leave-and-return into one resumes line: pure.
add_executable(seam_hub_fold_test
    seam_hub_fold_test.cpp
)
target_include_directories(seam_hub_fold_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(seam_hub_fold_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_fold_test COMMAND seam_hub_fold_test)

# The single writer of the session sheet. Each case sets its own conf at run
# time; the default conf here only keeps a stray session out of ~/Documents.
# The four-thread case leaves its sheet in hub-sheet-roundtrip/, which
# hub_sheet_roundtrip (Python block above) checks with tools/hub-sheet.py.
add_executable(seam_hub_writer_test
    seam_hub_writer_test.cpp
)
target_include_directories(seam_hub_writer_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_link_libraries(seam_hub_writer_test PRIVATE seam_hub Threads::Threads)
target_compile_features(seam_hub_writer_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_writer_test COMMAND seam_hub_writer_test)
set_tests_properties(seam_hub_writer_test PROPERTIES
    ENVIRONMENT "SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF};SEAM_HUB_TEST_SHEET_DIR=${CMAKE_BINARY_DIR}/hub-sheet-roundtrip"
    FIXTURES_SETUP hub_sheet
    FIXTURES_REQUIRED hub_test_sheets)

# The client against the real dylib, and against a stub that must be refused.
# Both go through SEAM_HUB_PATH, the only candidate when set.
add_executable(seam_hub_client_test
    seam_hub_client_test.cpp
)
target_include_directories(seam_hub_client_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
# The client loads the dylib at runtime: it must exist before the test runs.
add_dependencies(seam_hub_client_test seam_hub)
target_compile_features(seam_hub_client_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_client_test COMMAND seam_hub_client_test)
set_tests_properties(seam_hub_client_test PROPERTIES
    ENVIRONMENT "SEAM_HUB_PATH=$<TARGET_FILE:seam_hub>;SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF}"
    FIXTURES_REQUIRED hub_test_sheets)

add_library(hub_badversion_stub SHARED hub_badversion_stub.cpp)
target_include_directories(hub_badversion_stub PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
target_compile_features(hub_badversion_stub PRIVATE cxx_std_17)

add_executable(seam_hub_version_test
    seam_hub_version_test.cpp
)
target_include_directories(seam_hub_version_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugins/_common/hub
)
add_dependencies(seam_hub_version_test hub_badversion_stub)
target_compile_features(seam_hub_version_test PRIVATE cxx_std_17)
add_test(NAME seam_hub_version_test COMMAND seam_hub_version_test)
set_tests_properties(seam_hub_version_test PROPERTIES
    ENVIRONMENT "SEAM_HUB_PATH=$<TARGET_FILE:hub_badversion_stub>;SEAM_HUB_CONF=${SEAM_HUB_TEST_CONF}"
    FIXTURES_REQUIRED hub_test_sheets)
