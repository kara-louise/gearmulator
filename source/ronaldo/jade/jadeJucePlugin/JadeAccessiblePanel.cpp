#include "JadeAccessiblePanel.h"
#include "JadeAudioMidiSettings.h"

namespace jadeJucePlugin
{
	namespace
	{
		constexpr const char* buttonNames[] = {
			"Performance", "Patch", "Rhythm", "Undo", "System", "Effects", "Utility",
			"F1", "F2", "F3", "F4", "F5", "F6", "Exit",
			"Internal", "Card", "Preset A", "Preset B",
			"Tone A switch", "Tone B switch", "Tone C switch", "Tone D switch",
			"Select tone A", "Select tone B", "Select tone C", "Select tone D",
			"Decrease value", "Increase value",
			"Cursor up", "Cursor down", "Cursor left", "Cursor right", "Preview"
		};
		static_assert(std::size(buttonNames) == static_cast<size_t>(jadeLib::Button::Count));
	}

	AccessiblePanel::AccessiblePanel(juce::AudioProcessor& _processor, Controller& _controller)
		: juce::AudioProcessorEditor(_processor), m_controller(_controller)
	{
		setTitle("Jade front panel");
		m_soundName.setReadOnly(true);
		m_soundName.setExplicitFocusOrder(1);
		addAndMakeVisible(m_soundName);

#if JucePlugin_Build_Standalone
		if (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone)
		{
			m_audioMidiSettings.setExplicitFocusOrder(2);
			m_audioMidiSettings.onClick = [this] { showAudioMidiSettings(m_audioMidiSettings); };
			addAndMakeVisible(m_audioMidiSettings);
		}
#endif
		for (size_t i = 0; i < m_buttons.size(); ++i)
		{
			auto& button = m_buttons[i];
			button.setButtonText(buttonNames[i]);
			button.setWantsKeyboardFocus(true);
			button.setExplicitFocusOrder(static_cast<int>(i) + 3);
			button.onClick = [this, i]
			{
				if (m_pressed[i])
					return;
				m_controller.sendButton(static_cast<uint32_t>(i), true);
				m_pressed[i] = true;
				// Give the firmware time to scan each momentary press.
				startTimer(40);
			};
			addAndMakeVisible(button);
		}

		m_stateListener = m_controller.evStateUpdated.addListener([this] { refreshSoundName(); });
		refreshSoundName();
		m_controller.syncEditor();
		setSize(720, 320);
	}

	AccessiblePanel::~AccessiblePanel()
	{
		m_controller.evStateUpdated.removeListener(m_stateListener);
		timerCallback();
	}

	void AccessiblePanel::timerCallback()
	{
		stopTimer();
		for (size_t i = 0; i < m_pressed.size(); ++i)
		{
			if (m_pressed[i])
				m_controller.sendButton(static_cast<uint32_t>(i), false);
		}
		m_pressed.fill(false);
	}

	void AccessiblePanel::refreshSoundName()
	{
		const auto name = juce::String(m_controller.getPatchName()).trim();
		const auto text = name.isEmpty() ? juce::String("Sound name unavailable") : name;
		if (m_soundName.getText() == text)
			return;

		// NVDA may announce just the name of a read-only text editor on focus.
		m_soundName.setTitle("Current sound: " + text);
		m_soundName.setText(text, false);
		if (auto* handler = m_soundName.getAccessibilityHandler())
			handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
	}

	void AccessiblePanel::resized()
	{
		auto area = getLocalBounds().reduced(12);
		auto top = area.removeFromTop(32);
		if (m_audioMidiSettings.isVisible())
		{
			m_audioMidiSettings.setBounds(top.removeFromRight(170));
			top.removeFromRight(8);
		}
		m_soundName.setBounds(top);
		area.removeFromTop(8);

		constexpr int columns = 6;
		const auto width = area.getWidth() / columns;
		for (size_t i = 0; i < m_buttons.size(); ++i)
		{
			const auto index = static_cast<int>(i);
			m_buttons[i].setBounds(area.getX() + (index % columns) * width,
				area.getY() + (index / columns) * 42, width - 4, 36);
		}
	}
}
