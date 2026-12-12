# Jade accessibility preview for macOS

This is a test build of The Usual Suspects’ JD-990 emulator with an accessible editor developed by Kara Louise with Codex. Both Apple silicon and Intel code are included. The build is ad hoc signed and has not been notarised. If macOS blocks it, please report the exact message.

## Setup

1. Extract the whole ZIP. Start with Jade.app for a standalone test.
2. Jade needs the JD-990 firmware and three internal wave ROMs. Use your own ROM files in `~/Documents/The Usual Suspects/Jade/roms`. The ZIP contains no ROMs.
3. For a DAW test, copy the entire Jade.vst3 bundle to `~/Library/Audio/Plug-Ins/VST3` and rescan in the host. The preview has the same plug-in ID as official Jade. If you already use Jade, start with the standalone app. To test the VST3, back up the original bundle outside your host’s scan paths first, then restore it after testing.
4. The accessible panel opens by default. On the standalone build, use Audio and MIDI Settings to select your devices. In the plug-in, audio and MIDI come from the host.

## VoiceOver checks

- Open Jade and press Tab before using any VoiceOver commands to move focus. Check whether controls are reachable immediately and whether Current Sound includes the patch name.
- With focus in the panel, press Command+Shift+D to read the display. Try moving the cursor or changing a setting and listen for automatic feedback.
- Press Command+Shift+S to read all six soft-button labels, or Command+Shift+F1 through F6 for one label. On some keyboards you may need to hold Fn for the function keys.
- Press Command+Shift+L to read the panel lights. In Patch mode, toggle a tone switch and check that the reported enabled tones change.
- On a Patch, Performance, Rhythm or System edit page, select a parameter. Compare J and Command+Shift+P. Both should read the same label and value.
- Play a few notes. If using REAPER with OSARA, try focusing the plug-in editor from the FX chain, then repeat the display and soft-button checks.

Please report your Mac model or processor, macOS version, and whether you tested the standalone or a DAW. For anything unexpected, send the steps and the exact words VoiceOver spoke, if any.

Jade source and upstream credit are at https://github.com/kara-louise/gearmulator/tree/jade-macos-preview and https://github.com/dsp56300/gearmulator. Prism 0.18.4 source is at https://github.com/ethindp/prism/tree/v0.18.4. Licence and attribution files are in the Licences folder.
