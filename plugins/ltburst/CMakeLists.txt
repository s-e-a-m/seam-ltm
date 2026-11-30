cmake_minimum_required(VERSION 3.25.0)

project(seam-ltburst
    VERSION     ${CMAKE_PROJECT_VERSION}
    DESCRIPTION "SEAM LTBURST – Linkwitz fixed-frequency shaped tone-burst generator"
)

set(ltburst_sources
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.h
    source/ltburst_ids.h
    source/ltburst_dsp.h
    source/ltburst_processor.cpp
    source/ltburst_processor.h
    source/version.h
    resource/ltburst.uidesc
)

set(target ltburst)

smtg_add_vst3plugin(${target} ${ltburst_sources})
smtg_target_configure_version_file(${target})

target_compile_features(${target} PUBLIC cxx_std_17)
target_link_libraries(${target} PRIVATE sdk vstgui_support)
# seam_editor.h, the fixed-size editor every plugin opens (2026-11-30).
target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../_common)

smtg_target_add_plugin_resources(${target}
    RESOURCES
        resource/ltburst.uidesc
        ${CMAKE_CURRENT_SOURCE_DIR}/../_common/resource/seam_logo.png
        ${CMAKE_CURRENT_SOURCE_DIR}/../_common/resource/Fonts/SourceCodePro-Light.otf
)

if(SMTG_MAC)
    target_sources(${target} PRIVATE ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/macmain.cpp)
    smtg_target_set_exported_symbols(${target} "${vst3sdk_SOURCE_DIR}/public.sdk/source/main/macexport.exp")
    smtg_target_set_bundle(${target}
        BUNDLE_IDENTIFIER "io.github.s-e-a-m.ltburst"
        COMPANY_NAME      "SEAM"
    )
elseif(SMTG_LINUX)
    target_sources(${target} PRIVATE ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp)
endif()
