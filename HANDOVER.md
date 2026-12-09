# Jade accessibility handover

## Purpose

Use Jade's JD-990 emulation with a keyboard-operated, screen-reader-friendly front panel. The user specified the masonasons fork of TS Reborn as the reference. The Windows standalone is the first test target, with VST3 to follow.

## Source and current state

- Upstream is `dsp56300/gearmulator`. This checkout started at `beb7e281766cf5cb9baceaa2b135477e76d9b95e`.
- The public development fork is `kara-louise/gearmulator`. Work is on `jade-accessibility`; the fork's main branch follows upstream.
- The draft lives in `source/ronaldo/jade/jadeJucePlugin/JadeAccessiblePanel.*`. A rebuilt Jade instrument opens it when started with `JADE_ACCESSIBLE_PANEL=1`. The environment switch is temporary for initial testing.
- The draft maps the 33 labelled JUCE buttons to Jade's existing controller and exposes the name from the controller's mirrored temporary sound. Firmware graphics, tone switch states and contextual soft-key labels are pending.
- The installed Jade and TS Reborn builds were not modified.

## Decisions and integration notes

- Reviewed `masonasons/ensoniq-ts-reborn` at `f2d6e696db8f2073986f0977e3fcbc4cd12ee32c`. See `docs/tsapp.md` and `app/source/{PanelEditor.cpp,Speech.cpp,KeyMap.cpp,AccessibleControls.h}`.
- Match its interaction model for Jade: shortcuts that read the current display and lit LEDs, optional automatic speech for changed text in the focused instance, reviewable text, remappable panel keys that support holds and chords, and a key help mode that speaks assignments without activating them. Prism is the reference speech integration. TS Reborn's two-row shortcuts correspond to its hardware, so review Jade's display structure before assigning equivalent commands.
- Use `masonasons/hypersonic2-port` (`plugin/README.md`) as a reference for initial focus, reachable editing pages, patch navigation without moving focus, and reviewable status. TS Reborn's `AccessibleControls.h` already credits HS2 and Sound Canvas Bridge.
- Use Andre Louis's `OnjLouis/sound-canvas-bridge` as a reference for explicit preset loading, focus return after details, and direct entry of parameter values.
- Review Andre Louis's `OnjLouis/mu2026-hybrid` accessible Windows VST2 editor for useful workflows before deciding which patterns apply to Jade. Confirm behaviour in the intended host where possible.
- Keep MIDI, audio, ROM discovery and state in the Jade processor. Use `Controller::sendButton` so mode changes follow Jade's normal warm-reboot and state-restore path.
- `JadeLcd.cpp` receives the composited pixel frame. `jadeLib/firmwareHacksUi.cpp` already reads the SED1335 text layer. Investigate exporting that layer and cursor or field state from the board, then check where meaningful UI text is drawn into the graphics layer. Test real screens before treating extracted text as a complete transcript.

## Verification and next action

- Visual Studio 2022 C++ Build Tools, CMake and Windows SDK 10.0.26100.0 are installed. Pinned upstream submodules are checked out. The local build script is `../work/build-jade.ps1`.
- The Windows x64 Release standalone compiled from `c54e45b`. The exact local preview is `../outputs/Jade.exe` (SHA-256 `09e9386fce7cb1567f7ef3826f1f88a8754f71bf5e8108a0a524b78e3a3a3202`). Launch with `../outputs/Launch Jade accessibility preview.cmd` to enable the panel and use the isolated data directory in `../work/jade-test-data`.
- The standalone opened a Jade window and reported a valid ROM set in its isolated data directory. The separate Jade test console booted firmware 1.05 and rendered 8.01 seconds across the four demos, each with nonzero RMS. The Windows UI automation tool saw the window but could not inspect its controls. MIDI playback in the standalone, keyboard focus, button activation and NVDA speech are unverified.
- User confirmed Tab navigation in the first preview. With NVDA, the current sound field announced only its label on focus, and the patch name was available through object navigation.
- The sound focus build puts the patch name in the accessible name and retains it as reviewable text. With only that preview window open, the user confirmed NVDA reads the patch name when tabbing to Current sound.
- The user reported that JUCE's Options > Audio/MIDI Settings dialog was inaccessible. `JadeAudioMidiSettings.cpp` provides the preview's standalone settings from a front-panel Audio and MIDI settings button, following the interaction in the masonasons fork's `app/source/AudioMidiSettings.cpp`. It edits the standalone's existing device manager and saves through its settings path. Audio choices expose both the label and value in their accessible name, and MIDI inputs have individual toggles.
- The Windows x64 Release build passed. The launcher targets `../outputs/Jade Audio MIDI.exe` (SHA-256 `f6693f2deb31934532e9a7c4941130a75eceef76d7b3fe2f9d0d3842d4124046`). With only this candidate open, the user confirmed the dialog is accessible with NVDA and they can play Jade over MIDI with working audio, including ASIO. Individual announcements and Escape focus return were not reported separately.
- Next, check panel button activation and firmware response, then implement an on-demand readout of the firmware display. Close older preview windows and open the exact candidate before asking the user to test.
- Verify LCD text on a patch screen, a tone edit screen and a modal prompt before adding automatic announcements. Verify VST3 in the intended host separately.

Updated 9 December 2026 after building and smoke-testing the first Windows standalone.
