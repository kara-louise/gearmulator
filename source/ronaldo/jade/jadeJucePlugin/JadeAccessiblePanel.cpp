#include "JadeAccessiblePanel.h"
#include "JadeAudioMidiSettings.h"
#include "JadePatchManager.h"
#include "JadeProcessor.h"
#include "jucePluginLib/patchdb/search.h"

#include "jadeLib/jadeSysex.h"
#include "synthLib/os.h"

#include <algorithm>

#if JADE_USE_PRISM
#include <prism.h>
#endif

namespace jadeJucePlugin
{
	namespace
	{
		enum PanelTimer { releaseButtons, announceDisplay, initialFocus, watchShortcutKeys, readSelection };
		constexpr int displayQuietTimeMs = 180;
		const juce::KeyPress readDisplayKey('D', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
		const juce::KeyPress readParameterKey('P', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
		const juce::KeyPress readSoftButtonsKey('S', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
		const juce::KeyPress readPanelLightsKey('L', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);
		const juce::KeyPress keyHelpKey(juce::KeyPress::F1Key, juce::ModifierKeys::commandModifier, 0);
		const int softButtonKeys[] = {juce::KeyPress::F1Key, juce::KeyPress::F2Key, juce::KeyPress::F3Key,
			juce::KeyPress::F4Key, juce::KeyPress::F5Key, juce::KeyPress::F6Key};
		constexpr size_t firstSoftButton = static_cast<size_t>(jadeLib::Button::F1);

		int softButtonQuerySlot(const juce::KeyPress& _key)
		{
			if (_key.getModifiers() != (juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier))
				return -1;
			const auto match = std::find(std::begin(softButtonKeys), std::end(softButtonKeys), _key.getKeyCode());
			return match == std::end(softButtonKeys) ? -1 : static_cast<int>(match - std::begin(softButtonKeys));
		}

		std::array<juce::String, std::size(softButtonKeys)> softButtonLabels(const juce::String& _display)
		{
			const auto rows = juce::StringArray::fromLines(_display);
			std::array<juce::String, std::size(softButtonKeys)> labels;
			for (size_t i = 0; i < labels.size(); ++i)
			{
				const auto column = static_cast<int>(i) * 9;
				labels[i] = rows[9].substring(column, column + 9).trim();
			}

			// Utility lists two explicitly numbered actions per row instead.
			if (rows[1].trim() != "Utility")
				return labels;
			for (const auto& row : rows)
			{
				for (size_t i = 0; i < labels.size(); ++i)
				{
					const auto marker = "[F" + juce::String(static_cast<int>(i) + 1) + "] :";
					const auto start = row.indexOf(marker);
					if (start < 0)
						continue;
					const auto valueStart = start + marker.length();
					const auto next = row.indexOf(valueStart, "[F");
					auto label = row.substring(valueStart, next < 0 ? row.length() : next).trim();
					// Padding separates the menu label from text left by the underlying screen.
					const auto padding = label.indexOf("  ");
					labels[i] = padding < 0 ? label : label.substring(0, padding);
				}
			}
			return labels;
		}

		juce::String describeSoftButton(const std::array<juce::String, std::size(softButtonKeys)>& _labels, size_t _slot)
		{
			return "F" + juce::String(static_cast<int>(_slot) + 1) + ", "
				+ (_labels[_slot].isEmpty() ? juce::String("no label") : _labels[_slot]);
		}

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

		bool isAssignable(const juce::KeyPress& _key)
		{
			using Key = juce::KeyPress;
			return _key.isValid() && _key != readDisplayKey && _key != readParameterKey && _key != keyHelpKey
				&& _key != readSoftButtonsKey && _key != readPanelLightsKey && softButtonQuerySlot(_key) < 0
				&& !_key.isKeyCode(Key::tabKey) && !_key.isKeyCode(Key::escapeKey)
				&& !_key.isKeyCode(Key::returnKey) && !_key.isKeyCode(Key::spaceKey);
		}

		juce::String shortcutProperty(size_t _index)
		{
			return "accessiblePanelKey" + juce::String(static_cast<int>(_index));
		}

		// System firmware storage includes internal fields that the public record skips.
		int systemParameterIndex(const int _offset)
		{
			if (_offset >= 4 && _offset <= 13)
				return _offset - 3;
			if (_offset >= 18 && _offset <= 20)
				return _offset + 8;
			if ((_offset >= 21 && _offset <= 23) || (_offset >= 35 && _offset <= 43))
				return _offset - 6;
			if (_offset >= 27 && _offset <= 34)
				return _offset - 9;
			return -1;
		}

		juce::String parameterSpeech(const Controller& _controller, const jadeLib::ParameterSelection& _selection)
		{
			if (_selection.index < 0)
				return {};
			using Record = jadeLib::SelectionRecord;
			const auto value = _selection.value.empty() ? juce::String{} : ", " + juce::String(_selection.value);
			int offset = _selection.index;
			auto area = jadeLib::sysex::AreaTempPatch;
			if (_selection.record == Record::Performance)
				area = jadeLib::sysex::AreaTempPerf;
			else if (_selection.record == Record::System)
			{
				constexpr const char* internalLabels[] = {"Receive Exclusive", "Device ID", "Stack"};
				if (offset >= 24 && offset <= 26)
					return internalLabels[offset - 24] + value;
				offset = systemParameterIndex(offset);
				if (offset < 0)
					return {};
				area = jadeLib::sysex::AreaSystem;
			}
			else if (_selection.record == Record::RhythmCommon)
			{
				if (offset < 16)
					return "Rhythm Set Name Character " + juce::String(offset + 1) + value;
				if (offset == 16 || offset == 17)
					return juce::String(offset == 16 ? "Rhythm Set Level" : "Rhythm Set Pan") + value;
				if (offset >= 36 && offset <= 57)
				{
					area = jadeLib::sysex::AreaTempPerf;
					offset -= 11; // Shared chorus, delay and reverb fields.
				}
				else
				{
					constexpr int patchIndices[] = {
						18, 20, 21, 22, 23,                     // Feel, bend and control sources
						33, 34, 35, 36, 37, 38, 39,             // EQ
						63, 64, 65, 66, 67, 68                  // Effects control
					};
					if (offset < 18 || offset >= 18 + static_cast<int>(std::size(patchIndices)))
						return {};
					offset = patchIndices[offset - 18];
				}
			}
			else if (_selection.record == Record::RhythmKeyHeader)
			{
				if (offset < 10)
					return "Rhythm Tone Name Character " + juce::String(offset + 1) + value;
				constexpr const char* labels[] = {"Envelope Mode", "Mute Group", "Output Assign", "Effects Send Level"};
				return offset < 10 + static_cast<int>(std::size(labels)) ? labels[offset - 10] + value : juce::String{};
			}
			else if (_selection.record == Record::RhythmKeyTone)
			{
				// Rhythm's tone record reorders the same synthesis parameters.
				// These indices name the matching fields in Patch Tone A's public record.
				constexpr int toneIndices[] = {
					 0, -1,  2,  3,  4,  6,  7,  8,  9, 10, 11, 12, 64, 73, 13, 14,
					15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 65, 74,
					29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44,
					45, 66, 75, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 59, 60, 61,
					58, 62, 63, 68, 69, 70, 67, 71, 72, 56, 57, 76, 77, 78, 79, 80,
					81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91
				};
				if (offset >= static_cast<int>(std::size(toneIndices)) || toneIndices[offset] < 0)
					return {};
				offset = static_cast<int>(jadeLib::fw::TempPatchCommonSize) + toneIndices[offset];
			}
			uint8_t page = 0, part = 0;
			uint32_t index = 0;
			const auto address = jadeLib::sysex::makeAddress(area, 0, 0, 0) + static_cast<uint32_t>(offset);
			if (!Controller::addressToParam(address, page, index, part))
				return {};

			const auto& descriptions = _controller.getParameterDescriptions().getDescriptions();
			const auto description = std::find_if(descriptions.begin(), descriptions.end(), [&](const auto& _d)
			{
				return _d.page == page && (_d.index == index
					|| (_d.index + 1 == index && Controller::is14Bit(page, _d.index)));
			});
			if (description == descriptions.end())
				return {};

			juce::String name(description->name);
			if (name.startsWith("Tone"))
				name = name.substring(5);
			else if (name.startsWith("Patch"))
				name = name.substring(5);
			else if (name.startsWith("Perf"))
				name = name.substring(4);
			else if (name.startsWith("Sys"))
				name = name.substring(3);
			else if (name.startsWith("Part"))
				name = "Part" + juce::String(static_cast<int>(part) + 1) + name.substring(4);

			// Expand the abbreviations shared by parameter families before splitting the identifier.
			name = name.replace("PEnv", "PitchEnvelope").replace("TvfEnv", "TvfEnvelope")
				.replace("TvaEnv", "TvaEnvelope").replace("Cs1", "ControlSource1")
				.replace("Cs2", "ControlSource2");
			if (name == "Wave")
				name = "Waveform";
			if (name.startsWith("Name"))
				name = (_selection.record == Record::Performance ? "PerformanceNameCharacter" : "PatchNameCharacter")
					+ name.substring(4);

			using Characters = juce::CharacterFunctions;
			juce::String spaced;
			for (int i = 0; i < name.length(); ++i)
			{
				const auto ch = name[i];
				if (i > 0 && ((Characters::isUpperCase(ch)
					&& (Characters::isLowerCase(name[i - 1]) || Characters::isDigit(name[i - 1])))
					|| (Characters::isDigit(ch) && !Characters::isDigit(name[i - 1]))))
					spaced += " ";
				spaced += juce::String::charToString(ch);
			}

			const std::pair<const char*, const char*> terms[] = {
				{"Fxm", "FXM"}, {"Fx", "Effects"}, {"Tvf", "TVF"}, {"Tva", "TVA"},
				{"Lfo", "LFO"}, {"Sw", "Switch"}, {"Velo", "Velocity"}, {"KF", "Key Follow"},
				{"Ctrl", "Control"}, {"Src", "Source"}, {"Dest", "Destination"},
				{"Midi", "MIDI"}, {"Lcd", "LCD"}, {"Rx", "Receive"}, {"Eq", "EQ"}
			};
			auto words = juce::StringArray::fromTokens(spaced, false);
			for (auto& word : words)
				for (const auto& [abbreviation, expansion] : terms)
					if (word == abbreviation)
					{
						word = expansion;
						break;
					}
			return words.joinIntoString(" ") + value;
		}

		class ShortcutSettings final : public juce::Component
		{
		public:
			using Keys = std::array<juce::KeyPress, std::size(buttonNames)>;
			using Save = std::function<void(const Keys&)>;

			ShortcutSettings(const Keys& _keys, Save _save)
				: m_keys(_keys), m_save(std::move(_save))
			{
				m_actions.setTitle("Front-panel control");
				for (auto* control : std::array<juce::Component*, 5>{&m_actions, &m_assign, &m_clear, &m_status, &m_done})
				{
					control->setWantsKeyboardFocus(true);
					control->setExplicitFocusOrder(getNumChildComponents() + 1);
					addAndMakeVisible(control);
				}
				m_status.setReadOnly(true);
				m_status.setMultiLine(true);
				m_assign.onClick = [this]
				{
					m_capturing = true;
					showStatus("Press a shortcut. Escape cancels.");
					m_assign.grabKeyboardFocus();
				};
				m_clear.onClick = [this] { saveKey({}); };
				m_done.onClick = [this]
				{
					if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
						dialog->exitModalState(0);
				};
				refresh(0);
				showStatus("Choose a panel control. Read Display is Control Shift D. "
					"Read Selected Parameter is Control Shift P. "
					"Query a soft button with Control Shift F1 through F6, or all with Control Shift S. "
					"Read Panel Lights is " + readPanelLightsKey.getTextDescription() + ". "
					"Key Help is Control F1.");
				setSize(550, 215);
			}

			void focusActions() { m_actions.grabKeyboardFocus(); }

			bool keyPressed(const juce::KeyPress& _key) override
			{
				if (!m_capturing)
					return false;
				if (_key.isKeyCode(juce::KeyPress::tabKey) || _key.isKeyCode(juce::KeyPress::escapeKey))
				{
					m_capturing = false;
					showStatus("Shortcut assignment cancelled.");
					return !_key.isKeyCode(juce::KeyPress::tabKey);
				}
				if (!isAssignable(_key))
				{
					showStatus("That key is reserved. Try another shortcut, or press Escape to cancel.");
					return true;
				}
				m_capturing = false;
				saveKey(_key);
				return true;
			}

			void resized() override
			{
				auto area = getLocalBounds().reduced(12);
				m_actions.setBounds(area.removeFromTop(30));
				area.removeFromTop(8);
				auto buttons = area.removeFromTop(30);
				m_assign.setBounds(buttons.removeFromLeft(170).reduced(0, 1));
				m_clear.setBounds(buttons.removeFromLeft(155).reduced(5, 1));
				m_done.setBounds(buttons.removeFromRight(85));
				area.removeFromTop(8);
				m_status.setBounds(area);
			}

		private:
			void saveKey(const juce::KeyPress& _key)
			{
				const auto index = m_actions.getSelectedItemIndex();
				if (index < 0)
					return;
				const auto target = static_cast<size_t>(index);
				juce::String status(buttonNames[target]);
				status += _key.isValid() ? " assigned to " + _key.getTextDescription() : " shortcut cleared.";
				for (size_t i = 0; i < m_keys.size(); ++i)
				{
					if (i != target && _key.isValid() && m_keys[i] == _key)
					{
						m_keys[i] = {};
						status += ". Removed from " + juce::String(buttonNames[i]);
					}
				}
				m_keys[target] = _key;
				m_save(m_keys);
				showStatus(status);
				refresh(index);
				m_status.grabKeyboardFocus();
			}

			void refresh(int _selected)
			{
				m_actions.clear(juce::dontSendNotification);
				for (size_t i = 0; i < m_keys.size(); ++i)
				{
					const auto key = m_keys[i].isValid() ? m_keys[i].getTextDescription() : juce::String("Unassigned");
					m_actions.addItem(juce::String(buttonNames[i]) + ", " + key, static_cast<int>(i) + 1);
				}
				m_actions.setSelectedItemIndex(_selected, juce::dontSendNotification);
			}

			void showStatus(const juce::String& _text)
			{
				m_status.setTitle(_text);
				m_status.setText(_text, false);
			}

			Keys m_keys;
			Save m_save;
			juce::ComboBox m_actions;
			juce::TextButton m_assign{"Assign shortcut"}, m_clear{"Clear shortcut"}, m_done{"Done"};
			juce::TextEditor m_status;
			bool m_capturing = false;
		};

		class BrowserComboBox final : public juce::ComboBox
		{
			struct SelectedValue final : juce::AccessibilityTextValueInterface
			{
				explicit SelectedValue(const juce::ComboBox& _box) : box(_box) {}
				bool isReadOnly() const override { return true; }
				juce::String getCurrentValueAsString() const override { return box.getText(); }
				void setValueAsString(const juce::String&) override {}
				const juce::ComboBox& box;
			};

			class Handler final : public juce::AccessibilityHandler
			{
			public:
				explicit Handler(BrowserComboBox& _box)
					: juce::AccessibilityHandler(_box, juce::AccessibilityRole::comboBox,
						juce::AccessibilityActions()
							.addAction(juce::AccessibilityActionType::press, [&_box] { _box.showPopup(); })
							.addAction(juce::AccessibilityActionType::showMenu, [&_box] { _box.showPopup(); }),
						{std::make_unique<SelectedValue>(_box)}),
					  m_box(_box)
				{
				}

				juce::AccessibleState getCurrentState() const override
				{
					const auto state = juce::AccessibilityHandler::getCurrentState().withExpandable();
					return m_box.isPopupActive() ? state.withExpanded() : state.withCollapsed();
				}

			private:
				BrowserComboBox& m_box;
			};

			std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
			{
				// Use the component title as the label and the selection as its value.
				return std::make_unique<Handler>(*this);
			}
		};

		class AccessiblePatchBrowser final : public juce::Component, private juce::Timer
		{
		public:
			using Source = pluginLib::patchDB::DataSourceNodePtr;
			using Search = pluginLib::patchDB::Search;
			using Patch = pluginLib::patchDB::PatchPtr;

			AccessiblePatchBrowser(std::vector<Source> _sources,
				std::function<std::shared_ptr<Search>(const Source&)> _search,
				std::function<bool(const Patch&, pluginLib::patchDB::SearchHandle)> _load,
				std::function<void(const juce::String&)> _speak)
				: m_sources(std::move(_sources)), m_search(std::move(_search)),
				  m_loadPatch(std::move(_load)), m_speak(std::move(_speak))
			{
				m_bank.setTitle("Patch source");
				m_filter.setTitle("Search patch names");
				m_filter.setTextToShowWhenEmpty("Search patch names", juce::Colours::grey);
				m_patch.setTitle("Patch");
				m_bank.setTextWhenNothingSelected("Choose a patch source");
				m_patch.setTextWhenNothingSelected("Choose a patch");
				for (size_t i = 0; i < m_sources.size(); ++i)
					m_bank.addItem(juce::String(m_sources[i]->name), static_cast<int>(i + 1));

				int order = 1;
				for (auto* control : std::array<juce::Component*, 5>{&m_bank, &m_filter, &m_patch, &m_load, &m_close})
				{
					control->setExplicitFocusOrder(order++);
					addAndMakeVisible(control);
				}
				m_status.setAccessible(false);
				addAndMakeVisible(m_status);
				m_bank.onChange = [this] { changeBank(); };
				m_filter.onTextChange = [this] { refreshPatches(); };
				m_patch.onChange = [this] { m_load.setEnabled(m_patch.getSelectedItemIndex() >= 0); };
				m_load.onClick = [this]
				{
					const auto index = m_patch.getSelectedItemIndex();
					if (index < 0 || !m_results)
						return;
					if (m_loadPatch(m_visiblePatches[static_cast<size_t>(index)], m_results->handle))
						close();
					else
						setStatus("Could not load the selected patch.");
				};
				m_close.onClick = [this] { close(); };
				if (!m_sources.empty())
					m_bank.setSelectedItemIndex(0, juce::dontSendNotification);
				changeBank();
				setSize(560, 226);
			}

			void focusSource()
			{
				m_bank.grabKeyboardFocus();
				if (m_lastResultCount != 0)
					announceStatus();
			}

			void resized() override
			{
				auto area = getLocalBounds().reduced(12);
				for (auto* row : std::array<juce::Component*, 4>{&m_bank, &m_filter, &m_patch, &m_status})
				{
					row->setBounds(area.removeFromTop(30));
					area.removeFromTop(8);
				}
				m_load.setBounds(area.removeFromLeft(120).removeFromTop(32));
				area.removeFromLeft(8);
				m_close.setBounds(area.removeFromLeft(100).removeFromTop(32));
			}

		private:
			void close()
			{
				if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
					window->exitModalState(0);
			}

			void setStatus(const juce::String& _message)
			{
				if (m_status.getText() == _message)
					return;
				m_status.setText(_message, juce::dontSendNotification);
				if (isShowing())
					announceStatus();
			}

			void announceStatus()
			{
				const auto text = m_status.getText();
				if (text == m_lastAnnouncement)
					return;
				m_lastAnnouncement = text;
				m_speak(text);
			}

			void changeBank()
			{
				const auto index = m_bank.getSelectedItemIndex();
				m_results = index < 0 ? nullptr : m_search(m_sources[static_cast<size_t>(index)]);
				refreshPatches();
				startTimer(250);
			}

			void timerCallback() override
			{
				if (m_results && m_results->getResultSize() != m_lastResultCount)
					refreshPatches();
			}

			void refreshPatches()
			{
				m_patch.clear(juce::dontSendNotification);
				m_visiblePatches.clear();
				m_load.setEnabled(false);
				if (!m_results)
				{
					setStatus("No patch source is available.");
					return;
				}

				const auto filter = m_filter.getText().trim();
				{
					std::shared_lock lock(m_results->resultsMutex);
					m_lastResultCount = m_results->results.size();
					for (const auto& patch : m_results->results)
						if (juce::String(patch->name).containsIgnoreCase(filter) || filter.isEmpty())
							m_visiblePatches.push_back(patch);
				}
				pluginLib::patchDB::DataSource::sortByProgram(m_visiblePatches);
				for (size_t i = 0; i < m_visiblePatches.size(); ++i)
				{
					const auto name = juce::String(m_visiblePatches[i]->name).trim();
					m_patch.addItem(name.isEmpty() ? juce::String("Unnamed patch") : name, static_cast<int>(i + 1));
				}
				const auto count = static_cast<int>(m_visiblePatches.size());
				setStatus(juce::String(count) + (count == 1 ? " match" : " matches"));
				if (count > 0)
				{
					m_patch.setSelectedItemIndex(0, juce::dontSendNotification);
					m_load.setEnabled(true);
				}
			}

			std::vector<Source> m_sources;
			std::function<std::shared_ptr<Search>(const Source&)> m_search;
			std::function<bool(const Patch&, pluginLib::patchDB::SearchHandle)> m_loadPatch;
			std::function<void(const juce::String&)> m_speak;
			juce::String m_lastAnnouncement;
			std::shared_ptr<Search> m_results;
			std::vector<Patch> m_visiblePatches;
			size_t m_lastResultCount = 0;
			BrowserComboBox m_bank, m_patch;
			juce::TextEditor m_filter;
			juce::Label m_status;
			juce::TextButton m_load{"Load Patch"}, m_close{"Close"};
		};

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

		juce::String displayHeading(const juce::String& _display)
		{
			const auto rows = juce::StringArray::fromLines(_display);
			if (rows[1].trim() == "Utility")
				return "Utility";

			const auto top = rows[0].trim();
			// The top row groups the heading, subpage and live status in columns.
			const auto firstGap = top.indexOf("  ");
			if (firstGap < 0)
				return top;

			const auto context = top.substring(firstGap).trimStart();
			const auto subpage = context.upToFirstOccurrenceOf("  ", false, false);
			auto heading = top.substring(0, firstGap);
			if (subpage == "Play")
				heading = heading.upToFirstOccurrenceOf(" [", false, false);
			return (heading + " " + subpage).trim();
		}
	}

	class AccessiblePanel::Speech
	{
	public:
#if JADE_USE_PRISM
		Speech()
		{
			const auto modulePath = synthLib::getModuleFilePath();
			if (modulePath.empty())
				return;
			const auto moduleDirectory = juce::File(juce::String(modulePath)).getParentDirectory();
#if JUCE_MAC
			const auto library = moduleDirectory.getSiblingFile("Frameworks").getChildFile("libprism.dylib");
#else
			const auto library = moduleDirectory.getChildFile("prism.dll");
#endif
			if (!m_prism.open(library.getFullPathName()))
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

			constexpr auto activeScreenReader = PRISM_BACKEND_IS_SCREEN_READER | PRISM_BACKEND_IS_SUPPORTED_AT_RUNTIME;
			return (m_features(backend) & activeScreenReader) == activeScreenReader
				&& m_output(backend, _text.toRawUTF8(), true) == PRISM_OK;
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
		: juce::AudioProcessorEditor(_processor), m_controller(_controller),
		  m_config(static_cast<AudioPluginAudioProcessor&>(_processor).getConfig())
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
		m_keyboardSettings.setExplicitFocusOrder(4);
		m_keyboardSettings.onClick = [this] { showKeyboardSettings(); };
		addAndMakeVisible(m_keyboardSettings);
		m_srjvSlot.setExplicitFocusOrder(5);
		m_pcmSlot.setExplicitFocusOrder(6);
		m_patchBrowser.setExplicitFocusOrder(7);
		m_srjvSlot.onClick = [this] { chooseExpansion(true); };
		m_pcmSlot.onClick = [this] { chooseExpansion(false); };
		m_patchBrowser.onClick = [this] { showPatchBrowser(); };
		addAndMakeVisible(m_srjvSlot);
		addAndMakeVisible(m_pcmSlot);
		addAndMakeVisible(m_patchBrowser);
		refreshExpansionSlots();
		m_displayText.setTitle("Display text");
		m_displayText.setReadOnly(true);
		m_displayText.setMultiLine(true);
		m_displayText.setCaretVisible(true);
		m_displayText.setWantsKeyboardFocus(false);
		addAndMakeVisible(m_displayText);
		for (size_t i = 0; i < m_buttons.size(); ++i)
		{
			auto& button = m_buttons[i];
			button.setButtonText(buttonNames[i]);
			button.setWantsKeyboardFocus(true);
			button.setExplicitFocusOrder(static_cast<int>(i) + 8);
			const auto saved = juce::KeyPress::createFromDescription(m_config.getValue(shortcutProperty(i)));
			if (isAssignable(saved))
				m_shortcuts[i] = saved;
			button.onClick = [this, i]
			{
				if (m_pressed[i])
					return;
				if (!m_heldKeys[i])
					pressPanelButton(i);
				m_pressed[i] = true;
				// Give the firmware time to scan each momentary press.
				startTimer(releaseButtons, 40);
			};
			button.addKeyListener(this);
			addAndMakeVisible(button);
		}
		for (auto* control : std::array<juce::Component*, 8>{
			&m_soundName, &m_audioMidiSettings, &m_readDisplay, &m_keyboardSettings, &m_srjvSlot, &m_pcmSlot, &m_patchBrowser, &m_displayText})
			control->addKeyListener(this);

		m_stateListener = m_controller.evStateUpdated.addListener([this]
		{
			refreshSoundName();
			refreshExpansionSlots();
		});
		m_ledListener.set(m_controller.getSysexRemote().evLedsChanged, [this](const uint32_t _bitmap)
		{
			m_panelLights = _bitmap;
		});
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
		m_selectionListener.set(m_controller.getSysexRemote().evSelectedParameterChanged, [this](const jadeLib::ParameterSelection& _selection)
		{
			m_parameterSelection = _selection;
			m_selectedParameter = parameterSpeech(m_controller, _selection);
			deferPanelAnnouncement();
			if (isTimerRunning(readSelection) && m_selectedParameter.containsChar(','))
			{
				stopTimer(readSelection);
				if (hasKeyboardFocus(true))
					speakDisplay(m_selectedParameter);
			}
		});
		refreshSoundName();
		m_controller.syncEditor();
		setSize(720, 460);
	}

	AccessiblePanel::~AccessiblePanel()
	{
		m_controller.evStateUpdated.removeListener(m_stateListener);
		stopTimer(announceDisplay);
		stopTimer(releaseButtons);
		stopTimer(initialFocus);
		releasePanelButtons();
		stopTimer(watchShortcutKeys);
		stopTimer(readSelection);
		releaseShortcutButtons();
	}

	void AccessiblePanel::timerCallback(const int _timer)
	{
		if (_timer == initialFocus)
		{
			focusStandalonePanel();
			return;
		}
		if (_timer == watchShortcutKeys)
		{
			releaseShortcutButtons();
			return;
		}
		if (_timer == announceDisplay && std::any_of(m_heldKeys.begin(), m_heldKeys.end(), [](int _code) { return _code != 0; }))
		{
			// A held combination can change pages on release. Keep the pending
			// announcement until the complete gesture reaches the firmware.
			startTimer(announceDisplay, displayQuietTimeMs);
			return;
		}
		stopTimer(_timer);
		if (_timer == announceDisplay)
			announcePanelChange();
		else if (_timer == readSelection)
		{
			if (hasKeyboardFocus(true))
				speakDisplay(m_selectedParameter.isEmpty() ? juce::String("Selected parameter readout is available on Patch, Performance, Rhythm and System edit pages.")
					: m_selectedParameter + ", value unavailable.");
		}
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
			if (m_pressed[i] && !m_heldKeys[i])
				m_controller.sendButton(static_cast<uint32_t>(i), false);
		}
		m_pressed.fill(false);
	}

	void AccessiblePanel::pressPanelButton(size_t _index)
	{
		stopTimer(readSelection);
		using Button = jadeLib::Button;
		const auto button = static_cast<Button>(_index);
		const bool valueButton = button == Button::Inc || button == Button::Dec;
		if (!isTimerRunning(announceDisplay))
		{
			m_headingBeforePress = displayHeading(m_displayText.getText());
			m_soundBeforePress = m_soundName.getText();
			m_selectionBeforePress = m_selectedParameter;
			m_parameterBeforePress = m_parameterSelection;
			m_valueAdjustment = valueButton;
		}
		else
			m_valueAdjustment = m_valueAdjustment && valueButton;
		const bool modeChange = button == Button::Perform || button == Button::Patch || button == Button::Rhythm;
		m_announcementDeadline = juce::Time::getMillisecondCounterHiRes() + (modeChange ? 1500 : 850);
		startTimer(announceDisplay, modeChange ? 850 : 320);
		m_controller.sendButton(static_cast<uint32_t>(_index), true);
	}

	void AccessiblePanel::releaseShortcutButtons()
	{
		const auto* peer = getPeer();
		const bool panelActive = hasKeyboardFocus(true) && peer && peer->isFocused()
			&& !isCurrentlyBlockedByAnotherModalComponent();
		bool anyHeld = false;
		bool released = false;
		for (size_t i = 0; i < m_heldKeys.size(); ++i)
		{
			if (!m_heldKeys[i])
				continue;
			if (!panelActive || !juce::KeyPress::isKeyCurrentlyDown(m_heldKeys[i]))
			{
				m_heldKeys[i] = 0;
				released = true;
				if (!m_pressed[i])
					m_controller.sendButton(static_cast<uint32_t>(i), false);
			}
			else
				anyHeld = true;
		}
		if (!panelActive)
			m_keyHelp = false;
		if (released && !anyHeld && isTimerRunning(announceDisplay))
		{
			if (panelActive)
			{
				m_announcementDeadline = juce::Time::getMillisecondCounterHiRes() + 850;
				startTimer(announceDisplay, 320);
			}
			else
				stopTimer(announceDisplay);
		}
		m_helpKeyDown = panelActive && m_helpKeyDown && juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::F1Key);
		if (!anyHeld && !m_keyHelp && !m_helpKeyDown)
			stopTimer(watchShortcutKeys);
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

	void AccessiblePanel::showKeyboardSettings()
	{
		auto* settings = new ShortcutSettings(m_shortcuts, [panel = juce::Component::SafePointer<AccessiblePanel>(this)](const auto& _keys)
		{
			if (!panel)
				return;
			for (size_t i = 0; i < _keys.size(); ++i)
			{
				if (_keys[i] != panel->m_shortcuts[i])
					panel->m_config.setValue(shortcutProperty(i), _keys[i].isValid() ? _keys[i].getTextDescription() : juce::String());
			}
			panel->m_shortcuts = _keys;
			panel->m_config.saveIfNeeded();
		});
		juce::DialogWindow::LaunchOptions options;
		options.dialogTitle = "Jade keyboard shortcuts";
		options.content.setOwned(settings);
		options.componentToCentreAround = &m_keyboardSettings;
		options.useNativeTitleBar = true;
		options.resizable = false;
		auto* window = options.launchAsync();
		juce::ModalComponentManager::getInstance()->attachCallback(window, juce::ModalCallbackFunction::create(
			[button = juce::Component::SafePointer<PanelButton>(&m_keyboardSettings)](int)
			{
				if (button)
					button->grabKeyboardFocus();
			}));
		settings->focusActions();
	}

	void AccessiblePanel::showPatchBrowser()
	{
		auto& jade = static_cast<AudioPluginAudioProcessor&>(*getAudioProcessor());
		auto* manager = static_cast<PatchManager*>(jade.getPatchManager());
		std::vector<AccessiblePatchBrowser::Source> sources;
		manager->getDataSources(sources);
		std::erase_if(sources, [](const auto& _source) { return _source->name.empty(); });
		if (sources.empty())
		{
			speakDisplay("Patch sources are not available yet.");
			return;
		}
		std::sort(sources.begin(), sources.end(), [](const auto& _a, const auto& _b)
		{
			return std::tie(_a->type, _a->bank, _a->name) < std::tie(_b->type, _b->bank, _b->name);
		});

		const auto panel = juce::Component::SafePointer<AccessiblePanel>(this);
		auto* browser = new AccessiblePatchBrowser(std::move(sources),
			[panel, manager](const auto& _source) { return panel ? manager->getBrowserSearch(*_source) : nullptr; },
			[panel, manager](const auto& _patch, const auto _handle)
			{
				if (!panel || static_cast<const AudioPluginAudioProcessor&>(*panel->getAudioProcessor()).isRestoreSettling())
					return false;
				return manager->setSelectedPatch(_patch, _handle);
			},
			[panel](const juce::String& _text)
			{
				if (panel)
					panel->speakDisplay(_text);
			});
		juce::DialogWindow::LaunchOptions options;
		options.dialogTitle = "Jade Patch Browser";
		options.content.setOwned(browser);
		options.componentToCentreAround = &m_patchBrowser;
		options.useNativeTitleBar = true;
		options.resizable = false;
		auto* window = options.launchAsync();
		juce::ModalComponentManager::getInstance()->attachCallback(window, juce::ModalCallbackFunction::create([panel](int)
		{
			if (panel)
				panel->m_patchBrowser.grabKeyboardFocus();
		}));
		browser->focusSource();
	}

	bool AccessiblePanel::keyPressed(const juce::KeyPress& _key, juce::Component* _origin)
	{
		using Key = juce::KeyPress;
		const auto code = _key.getKeyCode();
		if (_key.isKeyCode(Key::tabKey))
			return false;
		if (_key == keyHelpKey || (m_keyHelp && _key.isKeyCode(Key::escapeKey)))
		{
			if (_key == keyHelpKey && m_helpKeyDown)
				return true;
			m_helpKeyDown = _key == keyHelpKey;
			m_keyHelp = !m_keyHelp;
			stopTimer(announceDisplay);
			startTimer(watchShortcutKeys, 20);
			speakDisplay(m_keyHelp ? "Key Help on. Press a key to hear its assignment. Escape exits." : "Key Help off.");
			return true;
		}

		const Key key(code, _key.getModifiers().getRawFlags() & juce::ModifierKeys::allKeyboardModifiers, 0);
		auto match = std::find(m_shortcuts.begin(), m_shortcuts.end(), key);
		if (match == m_shortcuts.end())
		{
			int heldModifiers = 0;
			for (size_t i = 0; i < m_heldKeys.size(); ++i)
				if (m_heldKeys[i])
					heldModifiers |= m_shortcuts[i].getModifiers().getRawFlags();
			if (heldModifiers)
				match = std::find(m_shortcuts.begin(), m_shortcuts.end(),
					Key(code, key.getModifiers().withoutFlags(heldModifiers), 0));
		}

		const auto index = static_cast<size_t>(match - m_shortcuts.begin());
		const auto querySlot = softButtonQuerySlot(key);
		if (m_keyHelp)
		{
			juce::String action;
			if (_key == readDisplayKey)
				action = "Read Display";
			else if (_key == readParameterKey)
				action = "Read Selected Parameter";
			else if (_key == readSoftButtonsKey)
				action = "Read All Soft Buttons";
			else if (_key == readPanelLightsKey)
				action = "Read Panel Lights";
			else if (querySlot >= 0)
				action = "Query " + describeSoftButton(softButtonLabels(m_displayText.getText()), static_cast<size_t>(querySlot));
			else if (match != m_shortcuts.end())
				action = index >= firstSoftButton && index < firstSoftButton + std::size(softButtonKeys)
					? describeSoftButton(softButtonLabels(m_displayText.getText()), index - firstSoftButton)
					: juce::String(buttonNames[index]);
			else if (_key == Key::spaceKey || _key == Key::returnKey)
				if (const auto* button = dynamic_cast<juce::Button*>(_origin))
					action = "presses " + button->getButtonText();
			speakDisplay(_key.getTextDescription() + ": " + (action.isEmpty() ? "Unassigned" : action));
			return true;
		}
		if (querySlot >= 0 || _key == readSoftButtonsKey)
		{
			stopTimer(announceDisplay);
			stopTimer(readSelection);
			const auto labels = softButtonLabels(m_displayText.getText());
			if (querySlot >= 0)
				speakDisplay(describeSoftButton(labels, static_cast<size_t>(querySlot)));
			else
			{
				juce::StringArray descriptions;
				for (size_t i = 0; i < labels.size(); ++i)
					descriptions.add(describeSoftButton(labels, i));
				speakDisplay(descriptions.joinIntoString(". "));
			}
			return true;
		}
		if (_key == readDisplayKey)
		{
			readDisplay();
			return true;
		}
		if (_key == readPanelLightsKey)
		{
			readPanelLights();
			return true;
		}
		if (_key == readParameterKey)
		{
			stopTimer(announceDisplay);
			stopTimer(readSelection);
			if (m_selectedParameter.isEmpty())
				speakDisplay("Selected parameter readout is available on Patch, Performance, Rhythm and System edit pages.");
			else if (m_selectedParameter.containsChar(','))
				speakDisplay(m_selectedParameter);
			else
				startTimer(readSelection, 1000); // Wait for the next visible phase of the blinking field.
			return true;
		}
		if (std::find(m_heldKeys.begin(), m_heldKeys.end(), code) != m_heldKeys.end())
			return true;
		if (match == m_shortcuts.end())
			return false;
		if (!m_heldKeys[index])
		{
			if (!m_pressed[index])
				pressPanelButton(index);
			m_heldKeys[index] = code;
			startTimer(watchShortcutKeys, 20);
		}
		return true;
	}

	void AccessiblePanel::readPanelLights()
	{
		stopTimer(announceDisplay);
		stopTimer(readSelection);
		if (!m_panelLights)
		{
			speakDisplay("Panel lights are not available yet.");
			return;
		}

		using Led = jadeLib::Led;
		const auto lit = [bitmap = *m_panelLights](Led _led)
		{
			return (bitmap & (1u << static_cast<unsigned>(_led))) != 0;
		};
		const char* const labels[] = {"Performance", "Patch", "Rhythm", "System", "Effects",
			"Undo", "User Internal", "User Card", "Preset A", "Preset B"};
		static_assert(std::size(labels) == static_cast<size_t>(Led::Part1));
		juce::StringArray summary;
		for (size_t i = 0; i < std::size(labels); ++i)
			if (lit(static_cast<Led>(i)))
				summary.add(labels[i]);

		if (lit(Led::Patch))
		{
			juce::StringArray enabled, selected;
			for (unsigned i = 0; i < 4; ++i)
			{
				const auto tone = juce::String::charToString(static_cast<juce::juce_wchar>('A' + i));
				if (lit(static_cast<Led>(static_cast<unsigned>(Led::Part1) + i)))
					enabled.add(tone);
				if (lit(static_cast<Led>(static_cast<unsigned>(Led::Part5) + i)))
					selected.add(tone);
			}
			summary.add(enabled.isEmpty() ? "No tones enabled" : "Tones enabled: " + enabled.joinIntoString(", "));
			summary.add(selected.isEmpty() ? "No tones selected" : "Tones selected: " + selected.joinIntoString(", "));
		}
		else
		{
			juce::StringArray parts;
			for (unsigned i = 0; i < 8; ++i)
				if (lit(static_cast<Led>(static_cast<unsigned>(Led::Part1) + i)))
					parts.add(juce::String(i + 1));
			if (!parts.isEmpty())
				summary.add("Part lights: " + parts.joinIntoString(", "));
		}
		speakDisplay(summary.isEmpty() ? "No panel lights lit." : summary.joinIntoString(". "));
	}

	void AccessiblePanel::refreshExpansionSlots()
	{
		const auto& processor = static_cast<const AudioPluginAudioProcessor&>(*getAudioProcessor());
		const auto refresh = [](PanelButton& _button, const char* _label, const std::string& _name)
		{
			const auto title = juce::String(_label) + ": " + (_name == "none" ? juce::String("Empty") : juce::String(_name));
			if (_button.getTitle() == title)
				return;
			_button.setTitle(title);
			if (auto* handler = _button.getAccessibilityHandler())
				handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
		};
		refresh(m_srjvSlot, "Expansion board", processor.getSelectedSrjvCardName());
		refresh(m_pcmSlot, "PCM card", processor.getSelectedPcmCardName());
	}

	void AccessiblePanel::chooseExpansion(const bool _srjv)
	{
		const auto& processor = static_cast<const AudioPluginAudioProcessor&>(*getAudioProcessor());
		const auto& cards = _srjv ? processor.getSrjvCards() : processor.getPcmCards();
		const auto selected = _srjv ? processor.getSelectedSrjvCard() : processor.getSelectedPcmCard();
		auto& button = _srjv ? m_srjvSlot : m_pcmSlot;
		juce::PopupMenu menu;
		menu.addItem(1, "Empty", true, selected >= cards.size());
		for (size_t i = 0; i < cards.size(); ++i)
			menu.addItem(static_cast<int>(i) + 2, juce::String(cards[i].name), true, i == selected);
		menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&button),
			[safe = juce::Component::SafePointer<AccessiblePanel>(this), _srjv](int _item)
			{
				if (!safe || _item == 0)
					return;
				auto& jade = static_cast<AudioPluginAudioProcessor&>(*safe->getAudioProcessor());
				const auto index = _item == 1 ? AudioPluginAudioProcessor::kNoCard : static_cast<uint32_t>(_item - 2);
				const auto selected = _srjv ? jade.getSelectedSrjvCard() : jade.getSelectedPcmCard();
				const bool fitted = index == selected || (_srjv ? jade.selectSrjvCard(index) : jade.selectPcmCard(index));
				auto& slot = _srjv ? safe->m_srjvSlot : safe->m_pcmSlot;
				safe->refreshExpansionSlots();
				slot.grabKeyboardFocus();
				safe->speakDisplay(fitted ? slot.getTitle() : juce::String("Could not change the expansion slot."));
			});
	}

	void AccessiblePanel::readDisplay()
	{
		stopTimer(announceDisplay);
		stopTimer(readSelection);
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

		const auto heading = displayHeading(m_displayText.getText());
		const bool pageChanged = heading.isNotEmpty() && heading != m_headingBeforePress;
		const auto sound = m_soundName.getText();
		const bool soundChanged = sound != m_soundBeforePress && sound != "Sound name unavailable";
		juce::StringArray summary;
		if (pageChanged)
			summary.add(heading);
		if (m_selectedParameter.isNotEmpty() && (pageChanged || m_selectedParameter != m_selectionBeforePress))
		{
			const bool sameParameter = m_parameterSelection.record == m_parameterBeforePress.record
				&& m_parameterSelection.index == m_parameterBeforePress.index;
			if (m_valueAdjustment && !pageChanged && sameParameter && m_selectionBeforePress.isNotEmpty())
			{
				if (!m_parameterSelection.value.empty())
					summary.add(juce::String(m_parameterSelection.value));
			}
			else
				summary.add(m_selectedParameter);
		}
		else if (soundChanged)
			summary.add("Current sound: " + sound);
		if (!summary.isEmpty())
			speakDisplay(summary.joinIntoString(". "));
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
		m_keyboardSettings.setBounds(top.removeFromRight(150));
		top.removeFromRight(8);
		m_readDisplay.setBounds(top.removeFromRight(125));
		top.removeFromRight(8);
		if (m_audioMidiSettings.isVisible())
		{
			m_audioMidiSettings.setBounds(top.removeFromRight(170));
			top.removeFromRight(8);
		}
		m_soundName.setBounds(top);
		area.removeFromTop(8);
		auto slots = area.removeFromTop(32);
		m_srjvSlot.setBounds(slots.removeFromLeft(160));
		slots.removeFromLeft(8);
		m_pcmSlot.setBounds(slots.removeFromLeft(160));
		slots.removeFromLeft(8);
		m_patchBrowser.setBounds(slots.removeFromLeft(140));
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
