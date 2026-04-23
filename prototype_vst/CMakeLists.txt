cmake_minimum_required(VERSION 3.22)

project(MetriqVisualizerVSTPrototype VERSION 0.1.0)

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
    BUNDLE_ID "org.metriq.visualizer.prototype"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Mtvq
    PLUGIN_CODE Mvpt
    FORMATS VST3 Standalone
    PRODUCT_NAME "Metriq Visualizer Prototype"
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
    set(VST3_BUNDLE_NAME "Metriq Visualizer Prototype.vst3")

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
