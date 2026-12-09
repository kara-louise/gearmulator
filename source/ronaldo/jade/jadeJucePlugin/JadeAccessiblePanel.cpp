#include "JadeAccessiblePanel.h"
#include "JadeAudioMidiSettings.h"

#if JADE_USE_PRISM
#include <prism.h>
#endif

namespace jadeJucePlugin
{
	namespace
	{
		enum PanelTimer { releaseButtons, announceDisplay, initialFocus };
		constexpr int displayQuietTimeMs = 180;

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

		juce::String spokenDisplayText(const juce::String& _text)
		{
			juce::StringArray spokenRows;
			for (const auto& row : juce::StringArray::fromLines(_text))
			{
				const auto words = juce::StringArray::fromTokens(row, false);
				if (!words.isEmpty())
					spokenRows.add(words.joinIntoString(" "));
			}
			return spokenRows.joinIntoString(". ");
		}
	}

	class AccessiblePanel::Speech
	{
	public:
#if JADE_USE_PRISM
		Speech()
		{
			const auto module = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
			if (!m_prism.open(module.getSiblingFile("prism.dll").getFullPathName()))
				return;
			const auto init = load<decltype(&prism_init)>("prism_init");
			m_shutdown = load<decltype(m_shutdown)>("prism_shutdown");
			m_acquire = load<decltype(m_acquire)>("prism_registry_acquire_best");
			m_free = load<decltype(m_free)>("prism_backend_free");
			m_features = load<decltype(m_features)>("prism_backend_get_features");
			m_output = load<decltype(m_output)>("prism_backend_output");
			if (init && m_shutdown && m_acquire && m_free && m_features && m_output)
				m_context = init(nullptr);
		}

		~Speech()
		{
			if (m_backend)
				m_free(m_backend);
			if (m_context)
				m_shutdown(m_context);
		}

		bool say(const juce::String& _text)
		{
			if (!m_context)
				return false;
			auto* backend = m_acquire(m_context);
			if (!backend)
				return false;
			if (m_backend)
				m_free(m_backend);
			m_backend = backend;

			constexpr auto speechBackends = PRISM_BACKEND_IS_SCREEN_READER | PRISM_BACKEND_IS_SPEECH_ENGINE;
			return (m_features(backend) & speechBackends) != 0 && m_output(backend, _text.toRawUTF8(), true) == PRISM_OK;
		}

	private:
		template <typename Function>
		Function load(const char* _name)
		{
			return reinterpret_cast<Function>(m_prism.getFunction(_name));
		}

		juce::DynamicLibrary m_prism;
		PrismContext* m_context = nullptr;
		PrismBackend* m_backend = nullptr;
		decltype(&prism_shutdown) m_shutdown = nullptr;
		decltype(&prism_registry_acquire_best) m_acquire = nullptr;
		decltype(&prism_backend_free) m_free = nullptr;
		decltype(&prism_backend_get_features) m_features = nullptr;
		decltype(&prism_backend_output) m_output = nullptr;
#else
		bool say(const juce::String&) { return false; }
#endif
	};

	AccessiblePanel::AccessiblePanel(juce::AudioProcessor& _processor, Controller& _controller)
		: juce::AudioProcessorEditor(_processor), m_controller(_controller)
	{
		setTitle("Jade front panel");
		m_soundName.setReadOnly(true);
		m_soundName.setWantsKeyboardFocus(true);
		m_soundName.setExplicitFocusOrder(1);
		addAndMakeVisible(m_soundName);

#if JucePlugin_Build_Standalone
		if (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone)
		{
			m_audioMidiSettings.setExplicitFocusOrder(2);
			m_audioMidiSettings.onClick = [this] { showAudioMidiSettings(m_audioMidiSettings); };
			addAndMakeVisible(m_audioMidiSettings);
			startTimer(initialFocus, 40);
		}
#endif
		m_readDisplay.setExplicitFocusOrder(3);
		m_readDisplay.onClick = [this] { readDisplay(); };
		addAndMakeVisible(m_readDisplay);
		m_displayText.setTitle("Display text");
		m_displayText.setReadOnly(true);
		m_displayText.setMultiLine(true);
		m_displayText.setCaretVisible(true);
		m_displayText.setExplicitFocusOrder(4 + static_cast<int>(m_buttons.size()));
		addAndMakeVisible(m_displayText);
		for (size_t i = 0; i < m_buttons.size(); ++i)
		{
			auto& button = m_buttons[i];
			button.setButtonText(buttonNames[i]);
			button.setWantsKeyboardFocus(true);
			button.setExplicitFocusOrder(static_cast<int>(i) + 4);
			button.onClick = [this, i]
			{
				if (m_pressed[i])
					return;

				if (!isTimerRunning(announceDisplay))
				{
					m_displayBeforePress = m_displayText.getText();
					m_soundBeforePress = m_soundName.getText();
				}
				const auto panelButton = static_cast<jadeLib::Button>(i);
				const bool modeChange = panelButton == jadeLib::Button::Perform
					|| panelButton == jadeLib::Button::Patch || panelButton == jadeLib::Button::Rhythm;
				m_announcementDeadline = juce::Time::getMillisecondCounterHiRes() + (modeChange ? 1500 : 850);
				startTimer(announceDisplay, modeChange ? 850 : 320);

				m_controller.sendButton(static_cast<uint32_t>(i), true);
				m_pressed[i] = true;
				// Give the firmware time to scan each momentary press.
				startTimer(releaseButtons, 40);
			};
			addAndMakeVisible(button);
		}

		m_stateListener = m_controller.evStateUpdated.addListener([this] { refreshSoundName(); });
		m_displayListener.set(m_controller.getSysexRemote().evLcdTextChanged, [this](const std::string& _text)
		{
			const auto text = _text.empty() ? juce::String("No readable text on the display.") : juce::String(_text);
			if (m_displayText.getText() == text)
				return;
			const auto caret = m_displayText.getCaretPosition();
			m_displayText.setText(text, false);
			m_displayText.setCaretPosition(juce::jmin(caret, text.length()));
			deferPanelAnnouncement();
		});
		refreshSoundName();
		m_controller.syncEditor();
		setSize(720, 420);
	}

	AccessiblePanel::~AccessiblePanel()
	{
		m_controller.evStateUpdated.removeListener(m_stateListener);
		stopTimer(announceDisplay);
		stopTimer(releaseButtons);
		stopTimer(initialFocus);
		releasePanelButtons();
	}

	void AccessiblePanel::timerCallback(const int _timer)
	{
		if (_timer == initialFocus)
		{
			focusStandalonePanel();
			return;
		}
		stopTimer(_timer);
		if (_timer == announceDisplay)
			announcePanelChange();
		else
			releasePanelButtons();
	}

	void AccessiblePanel::focusStandalonePanel()
	{
		// The standalone creates its editor before the native window is shown.
		// Wait for the first activation, without raising the window ourselves.
		const auto* peer = getPeer();
		if (!isShowing() || !peer || !peer->isFocused() || isCurrentlyBlockedByAnotherModalComponent())
			return;

		// JUCE may already have focused the window chrome. A focused child of
		// this panel is the relevant test, even if global focus is non-null.
		if (!m_soundName.hasKeyboardFocus(false) && !isParentOf(getCurrentlyFocusedComponent()))
			m_soundName.grabKeyboardFocus();
		if (isParentOf(getCurrentlyFocusedComponent()))
			stopTimer(initialFocus);
	}

	void AccessiblePanel::releasePanelButtons()
	{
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
		deferPanelAnnouncement();
	}

	bool AccessiblePanel::keyPressed(const juce::KeyPress& _key)
	{
		const auto modifiers = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier;
		if (_key != juce::KeyPress('D', modifiers, 0))
			return false;
		readDisplay();
		return true;
	}

	void AccessiblePanel::readDisplay()
	{
		stopTimer(announceDisplay);
		speakDisplay(m_displayText.getText());
	}

	void AccessiblePanel::deferPanelAnnouncement()
	{
		if (isTimerRunning(announceDisplay))
		{
			const auto remaining = juce::roundToInt(m_announcementDeadline - juce::Time::getMillisecondCounterHiRes());
			startTimer(announceDisplay, juce::jlimit(1, displayQuietTimeMs, remaining));
		}
	}

	void AccessiblePanel::announcePanelChange()
	{
		if (!hasKeyboardFocus(true))
			return;

		const auto display = m_displayText.getText();
		const auto previousRows = juce::StringArray::fromLines(m_displayBeforePress);
		const auto currentRows = juce::StringArray::fromLines(display);
		juce::StringArray changedRows;
		if (!currentRows.isEmpty() && currentRows[0] == previousRows[0])
		{
			for (int row = 1; row < currentRows.size(); ++row)
			{
				if (currentRows[row].isNotEmpty() && currentRows[row] != previousRows[row])
					changedRows.add(currentRows[row]);
			}
		}
		const auto sound = m_soundName.getText();
		const bool soundChanged = sound != m_soundBeforePress && sound != "Sound name unavailable";
		if (changedRows.isEmpty() && (display != m_displayBeforePress || !soundChanged))
			changedRows.add(display);
		if (soundChanged)
			changedRows.insert(0, "Current sound: " + sound);
		speakDisplay(changedRows.joinIntoString("\n"));
	}

	void AccessiblePanel::speakDisplay(const juce::String& _text)
	{
		if (!m_speech)
			m_speech = std::make_unique<Speech>();
		const auto text = spokenDisplayText(_text);
		const auto spoken = m_speech->say(text.isEmpty() ? "No readable text on the display." : text);
		const juce::String title = spoken ? "Read Display" : "Read Display: speech unavailable. Review Display text on the panel.";
		if (title != m_readDisplay.getTitle())
		{
			m_readDisplay.setTitle(title);
			if (auto* handler = m_readDisplay.getAccessibilityHandler())
				handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
		}
	}

	void AccessiblePanel::resized()
	{
		auto area = getLocalBounds().reduced(12);
		auto top = area.removeFromTop(32);
		m_readDisplay.setBounds(top.removeFromRight(125));
		top.removeFromRight(8);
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
		const auto buttonRows = (static_cast<int>(m_buttons.size()) + columns - 1) / columns;
		area.removeFromTop(buttonRows * 42);
		m_displayText.setBounds(area);
	}
}
