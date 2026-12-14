# BandSketch UI Refresh Plan

Goal: make BandSketch feel like a calm, modern 2026 creative tool (GarageBand's
"press record and go", with the look of apps like Linear or Figma), not a
developer tool or a mixing console.

Who it's for: a songwriter or musician, not an audio engineer.

Started 2026-12-13, after v1.2. Tick items off as they land. Each step ends in
a build that works and a commit.

## The review in brief

1. **It looks like a developer tool.** Every button, dropdown, slider and
   checkbox is JUCE's default style. There are about 140 hard-coded colours
   across 10 files and 11 font sizes, in a non-Windows font.
2. **Everything is shown at once.** File buttons, quantize controls, six
   Smart Control knobs and the audio driver details all have the same weight.
3. **Core recording actions are hidden.** Arming a track, cycle, count-in
   and go-to-start have no visible controls, and no shortcut is shown anywhere.

## Step 1: Design system (LookAndFeel and theme)  - done

- [x] `Theme.h`: one place for every colour (background, surface, raised,
      border, text, muted text, accent, record, play, warning), corner radii and
      the font (Segoe UI Variable, falling back to Segoe UI)
- [x] `BandSketchLookAndFeel`, so every control is drawn in the new style:
  - [x] flat pill buttons (no outlines, a soft hover, strong colour when toggled on)
  - [x] dropdowns (flat, a quiet chevron, a placeholder when empty)
  - [x] popup menus (rounded, dark, a soft highlight)
  - [x] sliders: thin track, round thumb; mixer faders get a fader cap
  - [x] knobs (Smart Controls, pan): a value arc and a pointer, no blue blob
  - [x] checkboxes (the Click toggle)
  - [x] scrollbars: thin, grey, rounded (not the big blue bar)
  - [x] tooltips, text boxes, labels, and dialogs such as Audio Settings
- [x] Install it app-wide in `Main.cpp`, cleared safely at shutdown
- [x] The window background and transport colours come from the theme

## Step 2: Transport bar  - done

- [x] Remove the painted "BandSketch" title (the Windows title bar already says it)
- [x] New/Open/Save/Save As/Export become one File menu button
- [x] Icon transport buttons: go to start, Play/Stop, Record, Cycle
  (fixed width, centred). Record turns solid red while recording and pulses
  during the count-in.
- [x] Count-in toggle next to Click (Click now lives in the position display, with the beat lights)
- [x] Position display in one rounded "LCD": `5.2.1 | 150 BPM | 4/4`, with
  the beat flash built in
- [x] BPM: one value you drag or double-click to type (Tap tempo was tried, then removed: too easy to change the song by accident)
- [x] Audio Settings becomes a gear icon

## Step 3: Track headers  - done

- [x] An explicit record-arm button that is red when armed, with a red-tinted
  header while armed and a pulsing dot while recording
- [x] M and S as pill toggles with strong fills; M dims the whole row, S glows yellow
- [x] A (automation) moves out of the M/S cluster, so it's not a mix control
- [x] Level meter next to the colour stripe; volume and pan easier to hit
- [x] Hints like "click to record here" only on empty tracks
- [x] Instrument picker shows a short name with an icon, not a cut-off dropdown
- [x] Tighter gaps between tracks (4 to 6 px); calmer lane backgrounds

## Step 4: Progressive disclosure (plus text size)  - done

- [x] Quantize and Strength appear only when an instrument region is selected
- [x] Timeline scrollbar hidden at Zoom to Fit
- [x] Smart Controls panel can be collapsed (B key or its button); your choice is remembered
- [x] Status bar: two small status dots (mic, MIDI keyboard) with the driver
  details in a tooltip; drop the bold "Play a key..." text
- [x] A keyboard shortcut overlay (the ? key), and shortcuts named in every tooltip
- [x] Hide the fade handles while automation is shown, and move the VOLUME
  label off region names
- [x] One text-size scale in Theme.h, larger and higher-contrast text
- [x] Interface size (Ctrl + / Ctrl - / Ctrl 0, File > Interface Size: 90-150%), remembered

## Step 5: First-run flow and Windows polish  - done

- [x] A single "+" button that asks what you want to record (Voice/Guitar,
  Keyboard, Drums) and sets the track up
- [x] Remember the window size and position between launches
- [x] A bigger, easier playhead handle, and a "drag here to loop" hint in the ruler
- [x] Interface size starts at 125% on big screens (100% on smaller ones) until you pick one

## Afterwards

- [x] Build the 1.3 installer once steps 1 to 5 are in (BandSketch-1.3.0-Setup.exe)
