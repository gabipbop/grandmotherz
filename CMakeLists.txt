cmake_minimum_required(VERSION 3.25)

project(GRANDMOTHERZ VERSION 0.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GMZ_BUILD_TESTS "Construit les cibles de tests" ON)
option(GMZ_WARNINGS_AS_ERRORS "Traite les warnings comme des erreurs" OFF)
option(GMZ_SANITIZE "AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(GMZ_COPY_PLUGINS "Copie les plugins dans ~/Library/Audio/Plug-Ins après le build" OFF)

if(GMZ_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Identité : seul endroit où le nom et les codes sont définis.
set(GMZ_DISPLAY_NAME "GRANDMOTHERZ")
set(GMZ_HOST_NAME "GRANDMOTHERZ")          # ASCII obligatoire (nom vu par la DAW)
set(GMZ_FILE_NAME "Grandmotherz")
set(GMZ_COMPANY_NAME "Raw Powa Studio")
set(GMZ_MANUFACTURER_CODE "Rwps")
set(GMZ_PLUGIN_CODE "Gmtz")
set(GMZ_BUNDLE_ID "com.rawpowastudio.grandmotherz")

# AU seulement sur Mac ; ailleurs (Windows) : VST3 et Standalone.
if(APPLE)
    set(GMZ_FORMATS VST3 AU Standalone)
else()
    set(GMZ_FORMATS VST3 Standalone)
    set(GMZ_COPY_PLUGINS OFF)
endif()

add_library(gmz_warnings INTERFACE)
if(MSVC)
    target_compile_options(gmz_warnings INTERFACE /W4)
else()
    target_compile_options(gmz_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    if(GMZ_WARNINGS_AS_ERRORS)
        target_compile_options(gmz_warnings INTERFACE -Werror)
    endif()
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(GMZ_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    enable_testing()
endif()

# Cœur pur (aucun JUCE) : DSP, notes, séquenceur, patch bay, moteur. Partagé par le plugin, les tests et les outils.
add_library(gmz_core STATIC
    Source/Core.cpp
    Source/Voices/VoiceAllocator.cpp
    Source/Engine/Voice.cpp
    Source/Engine/Engine.cpp
    Source/Engine/OutputStage.cpp
    Source/DSP/SpringReverb.cpp
    Source/Sequencer/ArpSeq.cpp)
target_include_directories(gmz_core PUBLIC Source)
target_link_libraries(gmz_core PRIVATE gmz_warnings)

juce_add_plugin(Grandmotherz
    COMPANY_NAME "${GMZ_COMPANY_NAME}"
    COMPANY_COPYRIGHT "${GMZ_COMPANY_NAME}"
    PRODUCT_NAME "${GMZ_FILE_NAME}"
    PLUGIN_NAME "${GMZ_HOST_NAME}"
    BUNDLE_ID "${GMZ_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE "${GMZ_MANUFACTURER_CODE}"
    PLUGIN_CODE "${GMZ_PLUGIN_CODE}"
    VERSION "${PROJECT_VERSION}"
    FORMATS ${GMZ_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${GMZ_COPY_PLUGINS})

set(GMZ_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/State.cpp
    Source/Presets/PresetManager.cpp
    Source/Presets/FactoryPresets.cpp
    Source/UI/Panel.cpp
    Source/UI/Assets.cpp
    Source/UI/Controls.cpp
    Source/UI/Cables.cpp
    Source/UI/TopBar.cpp)
target_sources(Grandmotherz PRIVATE ${GMZ_PLUGIN_SOURCES})

# Visuels de l'interface rendus dans Blender (design/3d-test/README.md), compilés dans le plugin. Sans export
# (layout.json absent), le panneau reste vectoriel.
set(GMZ_UI_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/design/ui-assets" CACHE PATH "Visuels de l'interface")
if(EXISTS "${GMZ_UI_ASSETS_DIR}/layout.json")
    file(GLOB GMZ_UI_IMAGES CONFIGURE_DEPENDS "${GMZ_UI_ASSETS_DIR}/*@1x.png" "${GMZ_UI_ASSETS_DIR}/*@2x.png")
    list(FILTER GMZ_UI_IMAGES EXCLUDE REGEX "check_")
    juce_add_binary_data(GmzUiAssets HEADER_NAME GmzUiAssets.h NAMESPACE GmzUiAssets
        SOURCES "${GMZ_UI_ASSETS_DIR}/layout.json" ${GMZ_UI_IMAGES})
    target_link_libraries(Grandmotherz PRIVATE GmzUiAssets)
    target_compile_definitions(Grandmotherz PRIVATE GMZ_HAS_UI_ASSETS=1)
else()
    message(STATUS "GRANDMOTHERZ : pas de layout.json dans ${GMZ_UI_ASSETS_DIR}, interface vectorielle")
    target_compile_definitions(Grandmotherz PRIVATE GMZ_HAS_UI_ASSETS=0)
endif()

target_compile_definitions(Grandmotherz PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    GMZ_DISPLAY_NAME="${GMZ_DISPLAY_NAME}")

target_link_libraries(Grandmotherz
    PRIVATE
        gmz_core
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

set_source_files_properties(${GMZ_PLUGIN_SOURCES}
    TARGET_DIRECTORY Grandmotherz
    PROPERTIES COMPILE_OPTIONS "$<TARGET_PROPERTY:gmz_warnings,INTERFACE_COMPILE_OPTIONS>")

# Outils et tests qui instancient le processor hors temps réel.
function(gmz_link_processor target)
    target_link_libraries(${target} PRIVATE Grandmotherz gmz_core gmz_warnings)
    target_include_directories(${target} SYSTEM PRIVATE $<TARGET_PROPERTY:Grandmotherz,INCLUDE_DIRECTORIES>)
    target_compile_definitions(${target} PRIVATE $<TARGET_PROPERTY:Grandmotherz,COMPILE_DEFINITIONS>)
endfunction()

# GmzRender : capture PNG du panneau et rendus WAV des scénarios d'écoute.
add_executable(GmzRender tools/GmzRender.cpp)
gmz_link_processor(GmzRender)

if(GMZ_BUILD_TESTS)
    add_executable(GmzTests
        Tests/PitchTests.cpp
        Tests/VoiceAllocatorTests.cpp
        Tests/DspTests.cpp
        Tests/EngineTests.cpp
        Tests/ModulationTests.cpp
        Tests/ReverbTests.cpp
        Tests/ArpSeqTests.cpp
        Tests/PatchBayTests.cpp)
    target_link_libraries(GmzTests PRIVATE gmz_core gmz_warnings Catch2::Catch2WithMain)
    catch_discover_tests(GmzTests)

    add_executable(GmzProcessorTests Tests/ProcessorTests.cpp Tests/PresetTests.cpp Tests/EditorTests.cpp)
    gmz_link_processor(GmzProcessorTests)
    target_link_libraries(GmzProcessorTests PRIVATE Catch2::Catch2)
    add_test(NAME "Processor : chargement et silence" COMMAND GmzProcessorTests "[processor]")
    add_test(NAME "Processor : réglages, MIDI et presets" COMMAND GmzProcessorTests "~[processor]")
endif()
