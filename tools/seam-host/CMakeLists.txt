# seam-host — the suite's command-line host (macOS).
# Built from the SDK's editorhost sample (public.sdk/samples/vst-hosting/
# editorhost), stripped to a CLI. A plain executable, not an .app bundle:
# it is run by make and ctest, never from the Finder.
set(SEAM_HOST_SDK ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting)

add_executable(seam-host
    source/main.mm
    source/host_core.h
    source/host_core.mm
    source/shot.h
    source/shot.mm
    ${SEAM_HOST_SDK}/plugprovider.cpp
    ${SEAM_HOST_SDK}/plugprovider.h
    ${SEAM_HOST_SDK}/module_mac.mm
)
set_source_files_properties(
    source/main.mm
    source/host_core.mm
    source/shot.mm
    ${SEAM_HOST_SDK}/module_mac.mm
    PROPERTIES COMPILE_FLAGS "-fobjc-arc")
target_compile_features(seam-host PRIVATE cxx_std_17)
target_link_libraries(seam-host PRIVATE sdk_hosting "-framework Cocoa" "-framework QuartzCore")
# Beside the SDK's validator and moduleinfotool: build/bin/<Config>/seam-host,
# the path doc/Makefile expects.
set_target_properties(seam-host PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
