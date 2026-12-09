#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JadeController.h"
#include "jadeLib/jadetypes.h"

namespace jadeJucePlugin
{
	class AccessiblePanel final : public juce::AudioProcessorEditor, private juce::Timer
	{
	public:
		AccessiblePanel(juce::AudioProcessor& _processor, Controller& _controller);
		~AccessiblePanel() override;

		void resized() override;

	private:
		void timerCallback() override;
		void refreshSoundName();
		bool keyPressed(const juce::KeyPress& _key) override;
		void readDisplay();

		class Speech;
		Controller& m_controller;
		juce::TextEditor m_soundName;
		juce::TextButton m_audioMidiSettings{"Audio and MIDI settings"};
		juce::TextButton m_readDisplay{"Read Display"};
		juce::TextEditor m_displayText;
		std::array<juce::TextButton, static_cast<size_t>(jadeLib::Button::Count)> m_buttons;
		std::array<bool, static_cast<size_t>(jadeLib::Button::Count)> m_pressed{};
		baseLib::Event<>::ListenerId m_stateListener;
		baseLib::EventListener<std::string> m_displayListener;
		std::unique_ptr<Speech> m_speech;
	};
}
