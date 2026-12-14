# The Drummer (v1.4)

BandSketch is for songwriters, not drummers. The Drummer gives you a good drum
part behind your song without programming a beat: pick a style, set two
sliders, and it writes the drums for you at your song's tempo.

It's a pattern generator, not an online AI: hand-written grooves per style,
plus rules for variation, fills and "human" feel. It works offline, instantly,
and the same settings always give the same part (until you ask for a new
variation).

What it writes is ordinary drum regions, so you can still move, copy, delete
or fine-tune them in the Step Sequencer.

## Step 1: The groove engine  - done

- [x] `DrumGroove` (Source/DrumGroove.h/.cpp): plain C++, no user interface
- [x] Styles: Rock, Pop, Hip-Hop, Funk, Ballad, Dance, Shuffle
- [x] Simple <-> Busy: hats from quarters to 8ths to 16ths, extra kicks,
      ghost notes, open hats
- [x] Soft <-> Loud: how hard everything is hit (a ride cymbal option can come with the new kits)
- [x] Tempo-aware: no 16th hats when it's too fast to play them
- [x] Swing per style (Shuffle = triplet feel, Hip-Hop and Funk a little)
- [x] Humanising: small changes in how hard and exactly when each hit lands
- [x] Fills every 4 or 8 bars (or none), with a crash on the bar after
- [x] Variation number: same number = same part; a new number = a new take
- [x] Time signatures: 4/4 fully; 3/4, 6/8 and others get a simpler groove
- [x] A preview tool (DrummerPreview) that writes each style to a WAV file
      with the 808 kit, so we can listen before any user interface exists

## Step 2: The Drummer panel  - done

- [x] Shown at the bottom (where Smart Controls are) when a Drums track is selected
- [x] Style cards, Simple/Busy and Soft/Loud sliders, Fills menu
- [x] "New variation" and "Fill my song with drums" (whole song, or the loop)
- [x] One undo step for the whole thing
- [x] Picking a style on an empty Drums track writes the drums straight away
- [x] A new Drums track opens the Drummer; "Sound" shows its Smart Controls
- [x] Editing a Drummer region (Step Sequencer / Piano Roll) makes it yours

## Step 3: Following the song  - done

- [x] Drums stop at the end of the song (the last region on any track) - done in step 2
- [x] Changing the style rewrites the Drummer's regions only (not ones you made) - done in step 2
- [x] Find the song's sections from your other tracks (where parts come in or drop out;
      one-bar gaps don't count, sections are at least 4 bars)
- [x] A fill just before each new section, and a crash on its first beat
- [x] An ending: a fill in the song's last bar, then one big hit (crash, kick, snare)
      on the first beat after it

## Step 4: More kits  <- next

- [x] 4a: Dance, Lo-Fi and Trap kits (synthesized, no download size), in the Drums
      track's instrument menu; a soft limit on the drum machine so big hits don't clip  <- waiting for your listen
- [ ] 4b: an acoustic kit (recorded drums, SFZ), after checking its licence
      Shortlist (licences as stated on each kit's page, checked 2026-12-13):
      * FreePats Acoustic Drum Kit (Lars Muldjord's kit, stereo SFZ) - CC BY 4.0
        (credit needed), FLAC 157 MiB - recommended
        https://freepats.zenvoid.org/Percussion/acoustic-drum-kit.html
      * Virtuosity Drums (Versilian Studios) - CC0, jazz kit, 1.1 GB, 6 mics; some
        percussion comes from other libraries (check those too)
      * AVL Drumkits (Glen MacArthur) - CC BY-SA 3.0, mono, 5 velocity layers
      * Salamander Drumkit (Alexander Holm) - CC BY-SA 3.0, ~370 MB
      Progress: FreePats kit downloaded (with your OK) to C:\dev\downloads\muldjordkit and
      extracted. "Acoustic Kit.sfz" written next to the original: keys moved to General MIDI,
      hi-hat choke added. Still to do:
        - a built-in choice "builtin:drums:acoustic" ("Acoustic Kit") that loads that SFZ
          (isDrumKit = true, so the Drummer and export treat it as drums; the 808 plays while it loads)
        - the kit installed to Documents\BandSketch\Drum Kits\Acoustic Kit (not the Instruments
          folder, so it isn't listed as a keyboard instrument); installer + build-installer.ps1
        - credit in Installer\Credits.txt: MuldjordKit by Lars Muldjord (CC BY 4.0), FreePats
          version by roberto@zenvoid.org, keys remapped by BandSketch
        - check it in the app; render a preview
