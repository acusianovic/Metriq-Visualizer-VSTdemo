cmake_minimum_required(VERSION 3.22)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VST_VERSION.txt" METRIQ_VST_VERSION)
string(STRIP "${METRIQ_VST_VERSION}" METRIQ_VST_VERSION)
if(NOT METRIQ_VST_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "prototype_vst/VST_VERSION.txt must contain a semantic version like 0.2.1")
endif()

project(MetriqVisualizerVSTPrototype VERSION ${METRIQ_VST_VERSION})

math(EXPR METRIQ_PLUGIN_VERSION_NUMBER
    "${PROJECT_VERSION_MAJOR} * 100 + ${PROJECT_VERSION_MINOR} * 10 + ${PROJECT_VERSION_PATCH}")
set(METRIQ_PLUGIN_VERSION_CODE "${METRIQ_PLUGIN_VERSION_NUMBER}")
if(METRIQ_PLUGIN_VERSION_NUMBER LESS 10)
    set(METRIQ_PLUGIN_VERSION_CODE "00${METRIQ_PLUGIN_VERSION_NUMBER}")
elseif(METRIQ_PLUGIN_VERSION_NUMBER LESS 100)
    set(METRIQ_PLUGIN_VERSION_CODE "0${METRIQ_PLUGIN_VERSION_NUMBER}")
endif()
set(METRIQ_PLUGIN_VERSION_SUFFIX "v${PROJECT_VERSION}")
set(METRIQ_PLUGIN_PRODUCT_NAME "Metriq Visualizer Prototype 3D ${METRIQ_PLUGIN_VERSION_SUFFIX}")
set(METRIQ_PLUGIN_BUNDLE_ID "org.metriq.visualizer.prototype3d.v${PROJECT_VERSION_MAJOR}_${PROJECT_VERSION_MINOR}_${PROJECT_VERSION_PATCH}")
set(METRIQ_PLUGIN_CODE "Mvpt")

if(NOT DEFINED JUCE_DIR AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/externals/JUCE/CMakeLists.txt")
    message(FATAL_ERROR "Set JUCE_DIR to a local JUCE checkout or add JUCE at prototype_vst/externals/JUCE")
endif()

if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/externals/JUCE)
endif()

juce_add_plugin(MetriqVisualizerPrototype
    COMPANY_NAME "Metriq"
    BUNDLE_ID "${METRIQ_PLUGIN_BUNDLE_ID}"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Mtvq
    PLUGIN_CODE ${METRIQ_PLUGIN_CODE}
    FORMATS VST3 Standalone
    PRODUCT_NAME "${METRIQ_PLUGIN_PRODUCT_NAME}"
)

target_sources(MetriqVisualizerPrototype
    PRIVATE
        src/LiveFeatureExtractor.h
        src/PluginEditor.cpp
        src/PluginEditor.h
        src/PluginProcessor.cpp
        src/PluginProcessor.h
)

target_compile_features(MetriqVisualizerPrototype PRIVATE cxx_std_20)

target_compile_definitions(MetriqVisualizerPrototype
    PUBLIC
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
)

target_link_libraries(MetriqVisualizerPrototype
    PRIVATE
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(APPLE)
    find_program(CODESIGN_EXECUTABLE codesign)
    set(VST3_BUNDLE_NAME "${METRIQ_PLUGIN_PRODUCT_NAME}.vst3")

    if(CODESIGN_EXECUTABLE)
        add_custom_command(
            TARGET MetriqVisualizerPrototype_VST3
            POST_BUILD
            COMMAND "${CODESIGN_EXECUTABLE}" --force --deep --sign - "$<TARGET_BUNDLE_DIR:MetriqVisualizerPrototype_VST3>"
            VERBATIM
            COMMENT "Ad-hoc signing VST3 bundle after JUCE manifest generation"
        )
    else()
        message(WARNING "codesign not found; built VST3 bundles will need manual signing on macOS.")
    endif()

    set(VST3_INSTALL_DIR "/Library/Audio/Plug-Ins/VST3")

    add_custom_target(install_vst3
        COMMAND /bin/sh -c "rm -rf \"${VST3_INSTALL_DIR}/Metriq Visualizer Prototype\"*.vst3"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${VST3_INSTALL_DIR}/${VST3_BUNDLE_NAME}"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "$<TARGET_BUNDLE_DIR:MetriqVisualizerPrototype_VST3>"
                "${VST3_INSTALL_DIR}/${VST3_BUNDLE_NAME}"
        COMMAND "${CODESIGN_EXECUTABLE}" --verify --deep --strict --verbose=4
                "${VST3_INSTALL_DIR}/${VST3_BUNDLE_NAME}"
        DEPENDS MetriqVisualizerPrototype_VST3
        VERBATIM
        COMMENT "Installing signed VST3 bundle to ${VST3_INSTALL_DIR}"
    )
endif()
