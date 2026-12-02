cmake_minimum_required(VERSION 3.22)
project(MechantMaster VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Version minimale de macOS")

option(COPY_AFTER_BUILD "Copier le .vst3 dans le dossier VST3 de l'utilisateur apres compilation" ON)
option(BUILD_SNAPSHOT "Construire l'outil de capture d'ecran de l'interface (developpement)" OFF)
set(JUCE_PATH "" CACHE PATH "Chemin vers une copie locale de JUCE (optionnel, sinon telechargee)")

if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

juce_add_plugin(MechantMaster
    BUNDLE_ID com.mechanthumain.mechantmaster
    COMPANY_NAME "Mechant Humain"
    PRODUCT_NAME "Mechant Master"
    PLUGIN_MANUFACTURER_CODE Mchh
    PLUGIN_CODE Mfn1
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Mastering Dynamics
    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD})

set(MF_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(MechantMaster PRIVATE ${MF_SOURCES})

# potards (filmstrips), matieres et polices embarques
juce_add_binary_data(MechantAssets SOURCES
    Assets/knob_cap.png
    Assets/knob_grey.png
    Assets/knob_metal.png
    Assets/tex_panel.png
    Assets/tex_brushed.png
    Assets/tex_dark.png
    Assets/fonts/Archivo-600.ttf
    Assets/fonts/Archivo-600i.ttf
    Assets/fonts/Archivo-700.ttf
    Assets/fonts/Archivo-800.ttf
    Assets/fonts/Archivo-800x.ttf
    Assets/fonts/ArchivoNarrow-700.ttf
    Assets/fonts/IBMPlexMono-500.ttf
    Assets/fonts/IBMPlexMono-600.ttf)
set_target_properties(MechantAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(MechantMaster PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MechantMaster
    PRIVATE
        MechantAssets
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Test hors-ligne du moteur audio (developpement)
option(BUILD_TESTS "Construire le test du moteur audio" OFF)
if(BUILD_TESTS)
    juce_add_console_app(MechantDspTest PRODUCT_NAME "MechantDspTest")
    target_sources(MechantDspTest PRIVATE Tests/DspTest.cpp ${MF_SOURCES})
    target_compile_definitions(MechantDspTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Mechant Master")
    target_link_libraries(MechantDspTest PRIVATE MechantAssets juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()

# Capture de l'interface en PNG, sans hote (developpement)
if(BUILD_SNAPSHOT)
    juce_add_console_app(MechantSnapshot PRODUCT_NAME "MechantSnapshot")
    target_sources(MechantSnapshot PRIVATE Tests/Snapshot.cpp ${MF_SOURCES})
    target_compile_definitions(MechantSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Mechant Master")
    target_link_libraries(MechantSnapshot PRIVATE MechantAssets juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
