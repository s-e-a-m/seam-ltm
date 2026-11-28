cmake_minimum_required(VERSION 3.25.0)

project(seam-bastone
    VERSION     ${CMAKE_PROJECT_VERSION}
    DESCRIPTION "SEAM BASTONE – STONE Family Decoder"
)

set(bastone_sources
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.h
    source/bastone_ids.h
    source/bastone_processor.cpp
    source/bastone_processor.h
    source/bastone_state.h
    source/bastone_views.h
    source/version.h
    resource/bastone.uidesc
)

set(target bastone)

smtg_add_vst3plugin(${target} ${bastone_sources})
smtg_target_configure_version_file(${target})

target_compile_features(${target} PUBLIC cxx_std_17)
target_include_directories(${target} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../_common
    ${CMAKE_CURRENT_SOURCE_DIR}/../_common/hub
    ${CMAKE_CURRENT_SOURCE_DIR}/../bamodulex/source
    ${CMAKE_CURRENT_SOURCE_DIR}/../strx/source
)
add_dependencies(${target} seam_hub)
target_link_libraries(${target} PRIVATE sdk vstgui_support)

smtg_target_add_plugin_resources(${target}
    RESOURCES
        resource/bastone.uidesc
        ${CMAKE_CURRENT_SOURCE_DIR}/../_common/resource/seam_logo.png
        ${CMAKE_CURRENT_SOURCE_DIR}/../_common/resource/Fonts/SourceCodePro-Light.otf
)

if(SMTG_MAC)
    target_sources(${target} PRIVATE ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/macmain.cpp)
    smtg_target_set_exported_symbols(${target} "${vst3sdk_SOURCE_DIR}/public.sdk/source/main/macexport.exp")
    smtg_target_set_bundle(${target}
        BUNDLE_IDENTIFIER "io.github.s-e-a-m.bastone"
        COMPANY_NAME      "SEAM"
    )
elseif(SMTG_LINUX)
    target_sources(${target} PRIVATE ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp)
endif()
