cmake_minimum_required(VERSION 3.22)

project(VoxCraftAI VERSION 5.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS Universal Binary architectures")
endif()

include(FetchContent)

# JUCE 8.0.9 (Audio plugin framework: VST3, AU, Standalone)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(JUCE)

# Signalsmith Stretch 1.4.0 (MIT, header-only polyphonic pitch/formant shifter; fetches signalsmith-linear)
FetchContent_Declare(
    signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 1.4.0
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(signalsmith-stretch)

set(VOXCRAFT_PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND VOXCRAFT_PLUGIN_FORMATS AU)
endif()

juce_add_binary_data(VoxCraftAssets
    SOURCES
        Assets/Mascot/voxbot_idle_front.png
        Assets/Mascot/voxbot_look_left.png
        Assets/Mascot/voxbot_cast_magic.png
        Assets/Mascot/voxbot_singing_happy.png
        Assets/Mascot/voxbot_scanning.png
        Assets/Mascot/voxbot_sleep.png
)

juce_add_plugin(VoxCraftAI
    COMPANY_NAME "VoxCraft Audio"
    COMPANY_WEBSITE "https://voxcraft.audio"
    COMPANY_EMAIL "support@voxcraft.audio"
    BUNDLE_ID "audio.voxcraft.VoxCraftAI"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_CURL TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE VxAu
    PLUGIN_CODE VxCf
    FORMATS ${VOXCRAFT_PLUGIN_FORMATS}
    PRODUCT_NAME "VoxCraft AI"
    VST3_CATEGORIES Fx Vocal
    AU_MAIN_TYPE kAudioUnitType_Effect
)

# Shared core library (DSP, AI, Presets, Settings, Processor, Editor) used by both plugin and tests
set(VOXCRAFT_CORE_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Parameters.h
    Source/Settings/Localization.h
    Source/Settings/PluginSettings.h
    Source/DSP/PitchDetector.h
    Source/DSP/TuneModule.h
    Source/DSP/CleanupModule.h
    Source/DSP/ToneModule.h
    Source/DSP/DynamicsModule.h
    Source/DSP/SpaceModule.h
    Source/DSP/FxModule.h
    Source/DSP/VocalChain.h
    Source/AI/VocalAnalyzer.h
    Source/AI/MixPromptBuilder.h
    Source/AI/LocalMixEngine.cpp
    Source/AI/LocalMixEngine.h
    Source/AI/AIMixClient.cpp
    Source/AI/AIMixClient.h
    Source/AI/SpeechRecognizer.cpp
    Source/AI/SpeechRecognizer.h
    Source/Presets/PresetManager.cpp
    Source/Presets/PresetManager.h
    Source/UI/VoxCraftLookAndFeel.h
    Source/UI/SpectrumEqComponent.h
    Source/UI/MascotCapsuleComponent.h
    Source/UI/PianoScaleComponent.h
    Source/UI/VoiceAnalyzerView.h
    Source/UI/BuddyPanelComponent.h
    Source/UI/ModulePanels.h
    Source/UI/PresetBrowserOverlay.h
    Source/UI/SettingsOverlay.h
)

target_sources(VoxCraftAI PRIVATE ${VOXCRAFT_CORE_SOURCES})

target_include_directories(VoxCraftAI PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

set(VOXCRAFT_COMPILE_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=1
)

if(UNIX AND NOT APPLE)
    find_package(CURL REQUIRED)
    list(APPEND VOXCRAFT_COMPILE_DEFS JUCE_USE_CURL=1)
endif()

if(MSVC)
    list(APPEND VOXCRAFT_COMPILE_DEFS NOMINMAX _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
    target_compile_options(VoxCraftAI PRIVATE /bigobj /W3 /utf-8)
endif()

target_compile_definitions(VoxCraftAI PUBLIC ${VOXCRAFT_COMPILE_DEFS})

target_link_libraries(VoxCraftAI
    PRIVATE
        VoxCraftAssets
        signalsmith-stretch
        juce::juce_audio_utils
        juce::juce_dsp
        $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>:CURL::libcurl>
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Standalone test suite (DSP, Variable Block Sizes, VocalAnalyzer, AI Parser, Presets, WAV Render)
add_executable(VoxCraftTests
    Tests/VoxCraftTests.cpp
    ${VOXCRAFT_CORE_SOURCES}
)

target_include_directories(VoxCraftTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(VoxCraftTests PRIVATE
    ${VOXCRAFT_COMPILE_DEFS}
    JUCE_STANDALONE_APPLICATION=1
)

if(MSVC)
    target_compile_options(VoxCraftTests PRIVATE /bigobj /W3 /utf-8)
endif()

target_link_libraries(VoxCraftTests
    PRIVATE
        VoxCraftAssets
        signalsmith-stretch
        juce::juce_audio_utils
        juce::juce_dsp
        $<$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>:CURL::libcurl>
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

enable_testing()
add_test(NAME VoxCraftUnitAndDSPTests COMMAND VoxCraftTests)
