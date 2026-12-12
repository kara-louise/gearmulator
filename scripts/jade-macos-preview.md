# Jade accessibility preview for macOS

This is a test build of The Usual Suspects’ JD-990 emulator with an accessible editor developed by Kara Louise with Codex. Both Apple silicon and Intel code are included. The build is ad hoc signed and has not been notarised. If macOS blocks it, please report the exact message.

## Setup

1. Extract the whole ZIP. Start with Jade.app for a standalone test.
2. Jade needs the JD-990 firmware and three internal wave ROMs. Use your own ROM files in `~/Documents/The Usual Suspects/Jade/roms`. The ZIP contains no ROMs.
3. For Logic Pro, quit Logic and copy the entire Jade.component bundle to `~/Library/Audio/Plug-Ins/Components`. The preview shares the official Jade Audio Unit identity. If you already have Jade Audio Unit installed, move that bundle out of Logic’s scan paths and keep it for restoring after the test. Reopen Logic and insert Jade as an Audio Unit instrument on a software instrument track. If it fails validation, check Jade in Logic Pro’s Plug-in Manager. [Apple’s plug-in troubleshooting guide](https://support.apple.com/en-gb/122179)
4. The accessible panel opens by default. On the standalone build, use Audio and MIDI Settings to select your devices. In the plug-in, audio and MIDI come from the host.

## VoiceOver checks

- Open Jade and press Tab before using any VoiceOver commands to move focus. Check whether controls are reachable immediately and whether Current Sound includes the patch name.
- With focus in the panel, press Command+Shift+D to read the full display text. Enter an edit page and listen for its heading, move to a parameter to hear its name and value, and use Inc or Dec to hear just the new value.
- Press Command+Shift+S to read all six soft-button labels, or Command+Shift+F1 through F6 for one label. On some keyboards you may need to hold Fn for the function keys.
- Press Command+Shift+L to read the panel lights. In Patch mode, toggle a tone switch and check that the reported enabled tones change.
- On a Patch, Performance, Rhythm or System edit page, select a parameter. Compare J and Command+Shift+P. Both should read the same label and value.
- Play a few notes. In Logic, try opening and focusing the Jade plug-in editor using the keyboard, then repeat the display, panel-light and parameter checks.

Please report your Mac model or processor, macOS version and, if applicable, Logic version. For anything unexpected, say which build you used and send the steps and the exact words VoiceOver spoke, if any.

Jade source and upstream credit are at https://github.com/kara-louise/gearmulator/tree/jade-macos-preview and https://github.com/dsp56300/gearmulator. Prism 0.18.4 source is at https://github.com/ethindp/prism/tree/v0.18.4. Licence and attribution files are in the Licences folder.
