#include "JadeAudioMidiSettings.h"

#if JucePlugin_Build_Standalone
#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace jadeJucePlugin
{
	namespace
	{
		constexpr int midiRowHeight = 28;

		class AudioChoice final : public juce::ComboBox
		{
			class Handler final : public juce::AccessibilityHandler
			{
			public:
				explicit Handler(AudioChoice& _choice)
					: juce::AccessibilityHandler(_choice, juce::AccessibilityRole::comboBox,
						juce::AccessibilityActions()
							.addAction(juce::AccessibilityActionType::press, [&_choice] { _choice.showPopup(); })
							.addAction(juce::AccessibilityActionType::showMenu, [&_choice] { _choice.showPopup(); })),
					m_choice(_choice)
				{
				}

				juce::String getTitle() const override
				{
					const auto value = m_choice.getText();
					return m_choice.getTitle() + (value.isEmpty() ? juce::String() : ": " + value);
				}

				juce::AccessibleState getCurrentState() const override
				{
					const auto state = juce::AccessibilityHandler::getCurrentState().withExpandable();
					return m_choice.isPopupActive() ? state.withExpanded() : state.withCollapsed();
				}

			private:
				AudioChoice& m_choice;
			};

			std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
			{
				return std::make_unique<Handler>(*this);
			}
		};

		class MidiInputToggle final : public juce::ToggleButton
		{
		public:
			MidiInputToggle(const juce::String& _name, juce::Viewport& _view)
				: juce::ToggleButton(_name), m_view(_view)
			{
				setTitle("MIDI input: " + _name);
				setWantsKeyboardFocus(true);
			}

			void focusGained(FocusChangeType _type) override
			{
				juce::ToggleButton::focusGained(_type);
				const auto top = m_view.getViewPositionY();
				const auto height = m_view.getViewHeight();
				m_view.setViewPosition(0, std::clamp(top, juce::jmin(getY(), getBottom() - height), getY()));
			}

		private:
			juce::Viewport& m_view;
		};

		// Named controls, a toggle per MIDI input and reviewable status follow
		// the standalone settings workflow in the masonasons TS Reborn fork.
		class AudioMidiSettings final : public juce::Component, private juce::ChangeListener
		{
		public:
			explicit AudioMidiSettings(juce::StandalonePluginHolder& _holder)
				: m_holder(_holder), m_devices(_holder.deviceManager)
			{
				setFocusContainerType(FocusContainerType::focusContainer);
				constexpr const char* names[] = {"Audio driver", "Output device", "Sample rate", "Buffer size"};
				for (size_t i = 0; i < m_choices.size(); ++i)
				{
					auto& choice = m_choices[i];
					auto& label = m_labels[i];
					label.setText(names[i], juce::dontSendNotification);
					label.setAccessible(false);
					addAndMakeVisible(label);
					choice.setTitle(names[i]);
					choice.setExplicitFocusOrder(static_cast<int>(i) + 1);
					addAndMakeVisible(choice);
				}
				m_choices[0].onChange = [this] { changeDriver(); };
				m_choices[1].onChange = [this] { changeOutput(); };
				m_choices[2].onChange = [this] { changeTiming(2); };
				m_choices[3].onChange = [this] { changeTiming(3); };

				m_refresh.setExplicitFocusOrder(5);
				m_refresh.onClick = [this]
				{
					if (auto* type = m_devices.getCurrentDeviceTypeObject())
						type->scanForDevices();
					update();
				};
				m_controlPanel.setExplicitFocusOrder(6);
				m_controlPanel.onClick = [this]
				{
					if (auto* device = m_devices.getCurrentAudioDevice(); device && device->showControlPanel())
					{
						m_devices.closeAudioDevice();
						m_devices.restartLastAudioDevice();
						m_holder.saveAudioDeviceState();
					}
					update();
				};
				addAndMakeVisible(m_refresh);
				addAndMakeVisible(m_controlPanel);

				m_midiLabel.setText("MIDI inputs", juce::dontSendNotification);
				m_midiLabel.setAccessible(false);
				addAndMakeVisible(m_midiLabel);
				m_midiView.setTitle("MIDI inputs");
				m_midiView.setExplicitFocusOrder(7);
				m_midiView.setWantsKeyboardFocus(false);
				m_midiView.setScrollBarsShown(true, false);
				m_midiView.setViewedComponent(&m_midiRows, false);
				addAndMakeVisible(m_midiView);

				m_status.setReadOnly(true);
				m_status.setMultiLine(true);
				m_status.setCaretVisible(true);
				m_status.setWantsKeyboardFocus(true);
				m_status.setExplicitFocusOrder(8);
				addAndMakeVisible(m_status);
				m_done.setExplicitFocusOrder(9);
				m_done.onClick = [this]
				{
					if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
						window->exitModalState(0);
				};
				addAndMakeVisible(m_done);

				m_devices.addChangeListener(this);
				setSize(640, 490);
				update();
			}

			~AudioMidiSettings() override { m_devices.removeChangeListener(this); }

			void focusFirstControl()
			{
				if (m_choices[0].isEnabled())
					m_choices[0].grabKeyboardFocus();
				else
					m_refresh.grabKeyboardFocus();
			}

			void resized() override
			{
				auto area = getLocalBounds().reduced(12);
				for (size_t i = 0; i < m_choices.size(); ++i)
				{
					auto row = area.removeFromTop(34).reduced(0, 3);
					m_labels[i].setBounds(row.removeFromLeft(125));
					m_choices[i].setBounds(row);
				}
				auto actions = area.removeFromTop(36).reduced(0, 3);
				m_refresh.setBounds(actions.removeFromLeft(145));
				actions.removeFromLeft(8);
				m_controlPanel.setBounds(actions.removeFromLeft(165));
				m_midiLabel.setBounds(area.removeFromTop(24));
				m_midiView.setBounds(area.removeFromTop(140));
				layoutMidiInputs();
				area.removeFromTop(8);
				m_done.setBounds(area.removeFromBottom(30).removeFromRight(90));
				area.removeFromBottom(6);
				m_status.setBounds(area);
			}

		private:
			static void fill(juce::ComboBox& _combo, const juce::StringArray& _items, int _selected)
			{
				juce::StringArray previous;
				for (int i = 0; i < _combo.getNumItems(); ++i)
					previous.add(_combo.getItemText(i));
				if (previous != _items)
				{
					_combo.clear(juce::dontSendNotification);
					_combo.addItemList(_items, 1);
				}
				_combo.setSelectedItemIndex(_selected, juce::dontSendNotification);
				_combo.setEnabled(!_items.isEmpty());
			}

			void announceCurrentChoice(size_t _index)
			{
				if (auto* handler = m_choices[_index].getAccessibilityHandler())
					handler->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
			}

			void changeListenerCallback(juce::ChangeBroadcaster*) override { update(); }

			void changeDriver()
			{
				const auto type = m_choices[0].getText();
				if (type.isEmpty() || type == m_devices.getCurrentAudioDeviceType())
					return;
				m_devices.setCurrentAudioDeviceType(type, true);
				finishChange(m_devices.getCurrentAudioDevice() ? juce::String() : "Could not open an audio device for " + type);
				announceCurrentChoice(0);
			}

			void changeOutput()
			{
				auto setup = m_devices.getAudioDeviceSetup();
				const auto name = m_choices[1].getText();
				if (name.isEmpty() || name == setup.outputDeviceName)
					return;
				setup.outputDeviceName = name;
				setup.sampleRate = 0;
				setup.bufferSize = 0;
				setup.useDefaultOutputChannels = true;
				finishChange(m_devices.setAudioDeviceSetup(setup, true));
				announceCurrentChoice(1);
			}

			void changeTiming(size_t _index)
			{
				auto setup = m_devices.getAudioDeviceSetup();
				const auto rate = m_choices[2].getSelectedItemIndex();
				const auto buffer = m_choices[3].getSelectedItemIndex();
				if (juce::isPositiveAndBelow(rate, m_rates.size()))
					setup.sampleRate = m_rates[rate];
				if (juce::isPositiveAndBelow(buffer, m_buffers.size()))
					setup.bufferSize = m_buffers[buffer];
				finishChange(m_devices.setAudioDeviceSetup(setup, true));
				announceCurrentChoice(_index);
			}

			void finishChange(juce::String _error)
			{
				m_error = std::move(_error);
				m_holder.saveAudioDeviceState();
				update();
				if (m_error.isNotEmpty())
					m_status.grabKeyboardFocus();
			}

			void update()
			{
				juce::StringArray types;
				for (auto* type : m_devices.getAvailableDeviceTypes())
					types.add(type->getTypeName());
				fill(m_choices[0], types, types.indexOf(m_devices.getCurrentAudioDeviceType()));
				const auto setup = m_devices.getAudioDeviceSetup();
				auto* type = m_devices.getCurrentDeviceTypeObject();
				const auto outputs = type ? type->getDeviceNames(false) : juce::StringArray();
				fill(m_choices[1], outputs, outputs.indexOf(setup.outputDeviceName));

				auto* device = m_devices.getCurrentAudioDevice();
				m_rates = device ? device->getAvailableSampleRates() : juce::Array<double>();
				m_buffers = device ? device->getAvailableBufferSizes() : juce::Array<int>();
				juce::StringArray rates, buffers;
				for (const auto rate : m_rates)
					rates.add(juce::String(juce::roundToInt(rate)) + " Hz");
				for (const auto samples : m_buffers)
					buffers.add(juce::String(samples) + " samples");
				fill(m_choices[2], rates, device ? m_rates.indexOf(device->getCurrentSampleRate()) : -1);
				fill(m_choices[3], buffers, device ? m_buffers.indexOf(device->getCurrentBufferSizeSamples()) : -1);
				m_controlPanel.setEnabled(device && device->hasControlPanel());
				updateMidiInputs();

				juce::String status;
				if (m_error.isNotEmpty())
					status << m_error << ". ";
				if (device)
					status << "Playing through " << device->getName() << " at "
						<< juce::roundToInt(device->getCurrentSampleRate()) << " Hz, "
						<< device->getCurrentBufferSizeSamples() << " samples. ";
				else
					status << "No audio output device is open. ";
				juce::StringArray enabled;
				for (const auto& input : m_inputs)
					if (m_devices.isMidiInputDeviceEnabled(input.identifier))
						enabled.add(input.name);
				if (m_inputs.isEmpty())
					status << "No MIDI inputs found. Connect one and choose Refresh devices.";
				else if (enabled.isEmpty())
					status << "No MIDI input is enabled.";
				else
					status << "Enabled MIDI inputs: " << enabled.joinIntoString(", ") << ".";
				if (m_status.getText() != status)
				{
					const auto caret = m_status.getCaretPosition();
					m_status.setTitle("Audio and MIDI status: " + status);
					m_status.setText(status, false);
					m_status.setCaretPosition(juce::jmin(caret, status.length()));
				}
			}

			void updateMidiInputs()
			{
				const auto inputs = juce::MidiInput::getAvailableDevices();
				if (inputs != m_inputs)
				{
					if (m_midiRows.hasKeyboardFocus(true))
						m_refresh.grabKeyboardFocus();
					m_toggles.clear();
					m_inputs = inputs;
					for (const auto& input : m_inputs)
					{
						auto toggle = std::make_unique<MidiInputToggle>(input.name, m_midiView);
						auto* button = toggle.get();
						button->setExplicitFocusOrder(static_cast<int>(m_toggles.size()) + 1);
						button->onClick = [this, button, id = input.identifier]
						{
							m_devices.setMidiInputDeviceEnabled(id, button->getToggleState());
							m_holder.saveAudioDeviceState();
							update();
						};
						m_midiRows.addAndMakeVisible(*button);
						m_toggles.push_back(std::move(toggle));
					}
					layoutMidiInputs();
				}
				for (int i = 0; i < m_inputs.size(); ++i)
					m_toggles[static_cast<size_t>(i)]->setToggleState(
						m_devices.isMidiInputDeviceEnabled(m_inputs[i].identifier), juce::dontSendNotification);
			}

			void layoutMidiInputs()
			{
				const int width = m_midiView.getWidth() - m_midiView.getScrollBarThickness();
				m_midiRows.setSize(juce::jmax(0, width), midiRowHeight * static_cast<int>(m_toggles.size()));
				int y = 0;
				for (auto& toggle : m_toggles)
				{
					toggle->setBounds(0, y, m_midiRows.getWidth(), midiRowHeight);
					y += midiRowHeight;
				}
			}

			juce::StandalonePluginHolder& m_holder;
			juce::AudioDeviceManager& m_devices;
			std::array<juce::Label, 4> m_labels;
			std::array<AudioChoice, 4> m_choices;
			juce::TextButton m_refresh{"Refresh devices"}, m_controlPanel{"Driver control panel"}, m_done{"Done"};
			juce::Label m_midiLabel;
			juce::Viewport m_midiView;
			juce::Component m_midiRows;
			juce::TextEditor m_status;
			juce::Array<double> m_rates;
			juce::Array<int> m_buffers;
			juce::Array<juce::MidiDeviceInfo> m_inputs;
			std::vector<std::unique_ptr<MidiInputToggle>> m_toggles;
			juce::String m_error;
		};
	}

	void showAudioMidiSettings(juce::Component& _launcher)
	{
		auto* holder = juce::StandalonePluginHolder::getInstance();
		if (!holder)
			return;
		auto settings = std::make_unique<AudioMidiSettings>(*holder);
		auto* content = settings.get();
		juce::DialogWindow::LaunchOptions options;
		options.dialogTitle = "Jade Audio and MIDI settings";
		options.content.setOwned(settings.release());
		options.componentToCentreAround = &_launcher;
		options.useNativeTitleBar = true;
		options.resizable = false;
		auto* window = options.launchAsync();
		juce::ModalComponentManager::getInstance()->attachCallback(window, juce::ModalCallbackFunction::create(
			[launcher = juce::Component::SafePointer<juce::Component>(&_launcher)](int)
			{
				if (launcher)
					launcher->grabKeyboardFocus();
			}));
		content->focusFirstControl();
	}
}
#endif
