#pragma once

#include <array>
#include <memory>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JadeController.h"
#include "jadeLib/jadetypes.h"

namespace jadeJucePlugin
{
	class AccessiblePanel final : public juce::AudioProcessorEditor, private juce::MultiTimer, private juce::KeyListener
	{
	public:
		AccessiblePanel(juce::AudioProcessor& _processor, Controller& _controller);
		~AccessiblePanel() override;

		void resized() override;

	private:
		void timerCallback(int _timer) override;
		void focusStandalonePanel();
		void releasePanelButtons();
		void pressPanelButton(size_t _index);
		void releaseShortcutButtons();
		void showKeyboardSettings();
		void showPatchBrowser();
		void refreshSoundName();
		void refreshExpansionSlots();
		void chooseExpansion(bool _srjv);
		bool keyPressed(const juce::KeyPress& _key, juce::Component* _origin) override;
		void readDisplay();
		void readPanelLights();
		void speakDisplay(const juce::String& _text);
		void deferPanelAnnouncement();
		void announcePanelChange();

		class PanelButton final : public juce::TextButton
		{
		public:
			using juce::TextButton::TextButton;

			bool keyPressed(const juce::KeyPress& _key) override
			{
				if (isEnabled() && _key == juce::KeyPress::spaceKey)
				{
					triggerClick();
					return true;
				}
				return juce::TextButton::keyPressed(_key);
			}
		};

		class Speech;
		Controller& m_controller;
		juce::PropertiesFile& m_config;
		juce::TextEditor m_soundName;
		PanelButton m_audioMidiSettings{"Audio and MIDI settings"};
		PanelButton m_readDisplay{"Read Display"};
		PanelButton m_keyboardSettings{"Keyboard shortcuts"};
		PanelButton m_srjvSlot{"Expansion board"};
		PanelButton m_pcmSlot{"PCM card"};
		PanelButton m_patchBrowser{"Patch Browser"};
		juce::TextEditor m_displayText;
		std::array<PanelButton, static_cast<size_t>(jadeLib::Button::Count)> m_buttons;
		std::array<bool, static_cast<size_t>(jadeLib::Button::Count)> m_pressed{};
		std::array<juce::KeyPress, static_cast<size_t>(jadeLib::Button::Count)> m_shortcuts{};
		std::array<int, static_cast<size_t>(jadeLib::Button::Count)> m_heldKeys{};
		bool m_keyHelp = false;
		bool m_helpKeyDown = false;
		baseLib::Event<>::ListenerId m_stateListener;
		baseLib::EventListener<std::string> m_displayListener;
		baseLib::EventListener<uint32_t> m_ledListener;
		std::optional<uint32_t> m_panelLights;
		baseLib::EventListener<jadeLib::ParameterSelection> m_selectionListener;
		juce::String m_selectedParameter;
		juce::String m_selectionBeforePress;
		jadeLib::ParameterSelection m_parameterSelection;
		jadeLib::ParameterSelection m_parameterBeforePress;
		bool m_valueAdjustment = false;
		std::unique_ptr<Speech> m_speech;
		juce::String m_headingBeforePress;
		juce::String m_soundBeforePress;
		double m_announcementDeadline = 0;
	};
}
