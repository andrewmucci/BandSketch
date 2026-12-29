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
  with a count-in (come in early and your first word is still there) and loop recording. **Takes:** record over a part and the old one is
  kept; pick the best take from the right-click menu.
- **Just a laptop?** That's enough to start. BandSketch records the plain sound of a built-in
  mic where Windows allows it, and shows big beat numbers to follow, so the click stays out
  of your recording.
- **Built-in tuner:** click **Tuner** (or press T), pluck a string, and it turns green
  when you're in tune.
- **Keyboard tracks:** play and record from a MIDI keyboard with a recorded piano,
  Electric Piano, Soft Pad, Simple Keys, Synth Bass or an 808 bass, then fix the notes in the **Piano Roll**.
- **No MIDI keyboard?** Click **Play drums** or **Play keys** (or press K) and use your
  computer's letter keys. The keys show each note and the letter to press, and every drum
  has its own little picture.
- **Chord pads:** switch the on-screen keys to **Chords** and one letter key plays a whole
  chord that fits your song's key.
- **Build a beat in layers:** turn the loop on, and each time around adds to your drums or
  keys instead of replacing them. Then right-click and **Repeat to End of Song**.
- **The Drummer:** pick a style (Rock, Pop, Hip-Hop, Funk, Ballad, Dance, Shuffle)
  and a famous beat (Boom Bap, Funky Drummer, the "Amen" break, Billie Jean...), slide Simple/Busy and Soft/Loud, then fill your whole song or
  add 4 or 8 bars at a time. Clean 4-bar blocks with a fill at the end of each, and an
  ending. The drums are ordinary MIDI notes, so you can edit them.
- **Drum kits:** a recorded Acoustic Kit, plus 808, Dance and Trap electronic kits.
  Draw beats in the **Step Sequencer**.
- **Sampler:** turn any recorded sound into an instrument you can play on the keyboard.
- **Smart Controls, Mixer and volume automation** to shape the sound, with presets
  for vocals, piano, acoustic guitar and drums. Like how one track sounds? Copy its
  Smart Controls to another. A strip above the Mixer's faders shows
  the whole song: drag along it to move through the song while you mix.
- **Pitch Correction:** one knob on any recorded track pulls the notes you sing to the
  nearest note. A little sounds natural and keeps your vibrato; all the way gives the
  robotic "auto-tune" sound. Your recording itself is never changed.
- **Song key:** set the key in the top bar (or let BandSketch suggest one by listening
  to your song) and Pitch Correction only uses notes that belong in that key.
- **Check my mix** (Ctrl+M): BandSketch listens to your song and lists what to fix, in
  plain words. The list stays open beside your tracks, so you can fix things right there,
  hear the moments that distorted, and put away what's on purpose.
- **Export as MP3 or WAV**, with **"Make it louder"**: brings your song up to the
  loudness of songs on streaming services (-14 LUFS), without distortion. It can also add a few seconds of silence before the song.
- **Autosave:** if BandSketch or Windows crashes, it offers to bring your work back.
- **Plug and play:** plug in an audio interface or USB mic and BandSketch switches to
  it by itself. If your interface's own ASIO driver is installed, it uses that.
- **Recordings that land on the beat:** known interfaces (see `Source/KnownInterfaces.h`)
  and ASIO drivers line up automatically. For anything else, BandSketch offers once to
  measure the real delay (8 clicks, about 6 seconds). The tempo is locked once you've
  recorded, so your takes never slide out of time.
- **Pick the input for each track** (In 1 / In 2): guitar on one input, mic on the
  other, no re-plugging.
- **Arrange your tracks:** drag a track by its name to move it up or down (its
  recordings go with it; the Mixer follows). Click the arrow next to a name to fold
  the track to half height, so the whole song fits on screen.
- **Select several recordings:** drag a box around them, then move or delete them together.
- **Add Harmony:** right-click a vocal and BandSketch sings a high part, a low part or both
  along with it, in your own voice, following your song's chords.
- **Song sections:** name the parts of your song (Intro, Verse, Chorus...), then drag a
  part to move it on every track at once, or right-click to copy, loop or delete it.
- **Works on any speakers:** recordings keep their timing and pitch even when your
  speakers run at a different sample rate (e.g. 48 kHz laptop speakers), and the sound
  reconnects by itself when your computer wakes from sleep, or when another program takes
  over your sound device for a while.
- **Export MIDI** to take your parts into another music app.
- **Add your own sounds:** drop SFZ instruments into `Documents\BandSketch\Instruments`
  (and drum kits into `Documents\BandSketch\Drum Kits`).

## Known interfaces

Through the normal Windows driver, most USB audio interfaces add more delay than
Windows reports, so recordings land late. For the interfaces below, BandSketch already
knows the real delay: recordings line up the moment you plug in.

| Interface | Extra delay |
|---|---|
| PreSonus Studio 24c | 56 ms |
| Sennheiser Profile (USB mic, with headphones in its jack) | 81 ms |

**Yours isn't listed?** BandSketch measures it once for you (about 6 seconds). Then click
**Share This Result**, and it opens a pre-filled form
([or fill it in yourself](../../issues/new?template=interface-delay.yml)). Your number gets
added to the list for the next version, so nobody with that interface has to measure again.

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
