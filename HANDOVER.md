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
- Keep MIDI, audio, ROM discovery and state in the Jade processor. Use `Controller::sendButton` so mode changes follow Jade's normal warm-reboot and state-restore path.
- `JadeLcd.cpp` receives the composited pixel frame. `jadeLib/firmwareHacksUi.cpp` already reads the SED1335 text layer. Investigate exporting that layer and cursor or field state from the board, then check where meaningful UI text is drawn into the graphics layer. Test real screens before treating extracted text as a complete transcript.

## Verification and next action

- The source diff passes Git's whitespace check. No Windows compiler or CMake was found on PATH and the standard Visual Studio locator was absent. Upstream submodules have not been fetched.
- Set up a Windows C++20 and CMake build with the upstream submodules. Build the Jade standalone and test boot and MIDI audio using the existing ROM set. Then check keyboard focus, spoken sound name, panel button activation and visible firmware response with NVDA. Compilation, audio, keyboard operation and speech are all unverified.
- Verify LCD text on a patch screen, a tone edit screen and a modal prompt before adding automatic announcements. Verify VST3 in the intended host separately.

Updated 9 December 2026 after the initial source integration.
