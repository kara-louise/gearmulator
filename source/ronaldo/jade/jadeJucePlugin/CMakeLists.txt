cmake_minimum_required(VERSION 3.15)

project(jadeJucePlugin VERSION ${CMAKE_PROJECT_VERSION})

set(SOURCES
	parameterDescriptions_jade.json

	JadeTypes.h
	JadeAccessiblePanel.cpp  JadeAccessiblePanel.h
	JadeAudioMidiSettings.cpp JadeAudioMidiSettings.h
	JadeController.cpp       JadeController.h
	JadeEditor.cpp           JadeEditor.h
	JadeEditorPanel.cpp
	JadeEditorTones.cpp
	JadeLcd.cpp              JadeLcd.h
	JadePatchManager.cpp     JadePatchManager.h
	JadePluginEditorState.cpp JadePluginEditorState.h
	JadeProcessor.cpp        JadeProcessor.h
	JadeSettingsDspAudio.cpp JadeSettingsDspAudio.h
	tus_settings_dspaudio_Jade.rml
	jadeToneDragButton.cpp   jadeToneDragButton.h
	jadeToneEnable.cpp       jadeToneEnable.h
	jadeToneMultiEdit.cpp    jadeToneMultiEdit.h
)

SET(ASSETS "parameterDescriptions_jade.json" "jade_init_patch.syx" "tus_settings_dspaudio_Jade.rml")

# The three Beely skins share one asset folder and differ only in their root
# rml (panel artwork + LCD colours), so they are registered against the same
# folder; addSkin() de-duplicates the shared file list.
addSkin("Jade" "jadeBeely" "skins/jadeBeely" "jadeBeely.rml")
addSkin("Jade" "jadeBeely Blue A" "skins/jadeBeely" "jadeBeelyBlueA.rml")
addSkin("Jade" "jadeBeely Blue B" "skins/jadeBeely" "jadeBeelyBlueB.rml")
# Jade FX only: its effects and the browser (JadePluginEditorState picks the skins of each build)
addSkin("Jade" "jadeBeely FX" "skins/jadeBeely" "jadeBeelyFx.rml")

# the skin files in the IDE, as addSkin() found them
list(APPEND SOURCES ${ASSETS_SKINS})

buildSkinHeader()

juce_add_binary_data(jadeJucePlugin_BinaryData SOURCES ${ASSETS} ${ASSETS_SKINS})

createJucePluginWithFX(jadeJucePlugin "Jade" "Tjad" "Tjaf" jadeJucePlugin_BinaryData jadeLib jadeLib/device.h jadeLib::Device)

set(gearmulator_JADE_PRISM_SDK "" CACHE PATH "Prism 0.18.4 SDK directory for direct Jade display speech")
if((WIN32 OR APPLE) AND gearmulator_JADE_PRISM_SDK)
	find_path(JADE_PRISM_INCLUDE prism.h PATHS "${gearmulator_JADE_PRISM_SDK}/include" NO_DEFAULT_PATH REQUIRED)
	target_include_directories(jadeJucePlugin PRIVATE "${JADE_PRISM_INCLUDE}")
	target_compile_definitions(jadeJucePlugin PRIVATE JADE_USE_PRISM=1)
endif()

option(gearmulator_JADE_ACCESSIBLE_PREVIEW "Open the accessible Jade panel by default" OFF)
if(gearmulator_JADE_ACCESSIBLE_PREVIEW)
	target_compile_definitions(jadeJucePlugin PRIVATE JADE_ACCESSIBLE_PREVIEW=1)
endif()
