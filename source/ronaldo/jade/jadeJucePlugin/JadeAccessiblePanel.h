#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JadeController.h"
#include "jadeLib/jadetypes.h"

namespace jadeJucePlugin
{
	class AccessiblePanel final : public juce::AudioProcessorEditor, private juce::MultiTimer
	{
	public:
		AccessiblePanel(juce::AudioProcessor& _processor, Controller& _controller);
		~AccessiblePanel() override;

		void resized() override;

	private:
		void timerCallback(int _timer) override;
		void focusStandalonePanel();
		void releasePanelButtons();
		void refreshSoundName();
		bool keyPressed(const juce::KeyPress& _key) override;
		void readDisplay();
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
		juce::TextEditor m_soundName;
		PanelButton m_audioMidiSettings{"Audio and MIDI settings"};
		PanelButton m_readDisplay{"Read Display"};
		juce::TextEditor m_displayText;
		std::array<PanelButton, static_cast<size_t>(jadeLib::Button::Count)> m_buttons;
		std::array<bool, static_cast<size_t>(jadeLib::Button::Count)> m_pressed{};
		baseLib::Event<>::ListenerId m_stateListener;
		baseLib::EventListener<std::string> m_displayListener;
		std::unique_ptr<Speech> m_speech;
		juce::String m_displayBeforePress;
		juce::String m_soundBeforePress;
		double m_announcementDeadline = 0;
	};
}
