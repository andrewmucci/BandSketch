# BandSketch: a free, open-source DAW for Windows

**BandSketch is a free, simple music recording app for Windows**, in the spirit of
GarageBand: get song ideas down fast. Record vocals or guitar from a USB mic or audio
interface, play keys from a MIDI keyboard, let the virtual Drummer play along, then
export an MP3 to share. No subscription, no ads, no account.

![BandSketch: tracks for piano, drums and recorded audio, with the Drummer panel](docs/screenshot.png)

## Download

Get the latest installer from the **[Releases page](https://github.com/andrewmucci/BandSketch/releases/latest)**:
download `BandSketch-x.y.z-Setup.exe` and run it.

> **"Windows protected your PC"?** That's normal for small independent apps that
> aren't code-signed (signing costs money). Click **More info**, then **Run anyway**.

Needs Windows 10 or 11 (64-bit). Installs just for you: no admin password needed.

## What it does

- **Record audio:** vocals, guitar, anything from your microphone or audio interface,
  with a count-in and loop recording. **Takes:** record over a part and the old one is
  kept; pick the best take from the right-click menu.
- **Built-in tuner:** click **Tuner** (or press T), pluck a string, and it turns green
  when you're in tune.
- **Keyboard tracks:** play and record from a MIDI keyboard with a recorded piano,
  Simple Keys or an 808 bass, then fix the notes in the **Piano Roll**.
- **The Drummer:** pick a style (Rock, Pop, Hip-Hop, Funk, Ballad, Dance, Shuffle),
  slide Simple/Busy and Soft/Loud, and it fills your song with drums, with fills before
  new sections and an ending. The drums are ordinary MIDI notes, so you can edit them.
- **Drum kits:** a recorded Acoustic Kit, plus 808, Dance and Trap electronic kits.
  Draw beats in the **Step Sequencer**.
- **Sampler:** turn any recorded sound into an instrument you can play on the keyboard.
- **Smart Controls, Mixer and volume automation** to shape the sound, with presets
  for vocals, piano, acoustic guitar and drums.
- **Export as MP3 or WAV**, with **"Make it louder"**: brings your song up to the
  loudness of songs on streaming services (-14 LUFS), without distortion.
- **Autosave:** if BandSketch or Windows crashes, it offers to bring your work back.
- **Recordings that land on the beat:** Audio Settings can measure your interface's
  real delay (8 clicks, about 6 seconds), and the tempo is locked once you've recorded,
  so your takes never slide out of time.
- **Pick the input for each track** (In 1 / In 2): guitar on one input, mic on the
  other, no re-plugging.
- **Export MIDI** to take your parts into another music app.
- **Add your own sounds:** drop SFZ instruments into `Documents\BandSketch\Instruments`
  (and drum kits into `Documents\BandSketch\Drum Kits`).

## Credits

- Piano: *KeyPleezer LivingRoom Upright (Micro Edition)* by Anders Eklov, CC BY-SA 4.0.
- Acoustic Kit: *MuldjordKit* by Lars Muldjord (FreePats version by roberto@zenvoid.org), CC BY 4.0.
- Built with [JUCE](https://juce.com) and [sfizz](https://sfz.tools/sfizz) (BSD-2-Clause).

Full details are in [Installer/Credits.txt](Installer/Credits.txt), which is also installed with the app.

## Licence

BandSketch is free and open source, under the **GNU Affero General Public License v3**
(see [LICENSE.md](LICENSE.md)). You may use, study, share and change it; if you share
a changed version, it must stay open source under the same licence.

## Building it yourself (for developers)

Windows, Visual Studio 2022 (C++), CMake 3.22+, plus JUCE 8 and sfizz
(by default at `C:\dev\JUCE` and `C:\dev\sfizz`; see the top of `CMakeLists.txt`).

```
cmake -S . -B build
cmake --build build --config Release
```

The installer (`Installer\build-installer.ps1`, needs Inno Setup) also bundles the
piano and the Acoustic Kit samples, which aren't stored in this repository: see
`Installer\BandSketch.iss` for where it expects them.
