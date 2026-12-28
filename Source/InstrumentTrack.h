#pragma once
// InstrumentTrack.h - a MIDI track with its own instrument: Piano, drums, 808...
//
// Each one bundles everything it needs to make sound:
//   midi        - its regions (the notes on the timeline), plus mute and solo
//   sfz         - the SFZ instrument chosen in its header menu (if any)
//   simpleKeys  - the built-in synth, which plays when no SFZ instrument is loaded
//   electricPiano, softPad, synthBass - more built-in synths (see ElectronicSynths.h)
//   bass808     - the built-in 808 bass   } (when chosen instead
//   drums       - the built-in drum machine } of Simple Keys)
//   effects     - its Smart Controls

#include "Automation.h"
#include "MidiTrack.h"
#include "SfzInstrument.h"
#include "SimpleKeysSynth.h"
#include "Bass808.h"
#include "ElectronicSynths.h"
#include "DrumMachine808.h"
#include "TrackEffects.h"
#include "DrumGroove.h"

struct InstrumentTrack
{
    // The instruments play at full level; the track's volume is applied after them.
    InstrumentTrack() { simpleKeys.setVolume (1.0f); sfz.volume = 1.0f; }

    MidiTrack midi;
    SfzInstrument sfz;
    SimpleKeysSynth simpleKeys;
    Bass808 bass808;
    ElectricPiano electricPiano;
    SoftPad softPad;
    SynthBass synthBass;
    DrumMachine808 drums;
    TrackEffects effects;

    // Which instrument is chosen, as text (this is also how songs store it):
    //   ""            = Simple Keys
    //   "builtin:808"   = the 808 bass
    //   "builtin:epiano", "builtin:pad", "builtin:synthbass" = Electric Piano, Soft Pad, Synth Bass
    //   "builtin:drums" = the drum machine
    //   "drumkit:<path>" = an .sfz drum kit you added to Documents\BandSketch\Drum Kits
    //   "song:<path>"   = a sampler made in this song (kept in the song's Samplers folder)
    //   anything else   = an .sfz file (see SongFile::instrumentToText)
    static inline const juce::String builtIn808 = "builtin:808";
    static inline const juce::String builtInElectricPiano = "builtin:epiano";
    static inline const juce::String builtInSoftPad = "builtin:pad";
    static inline const juce::String builtInSynthBass = "builtin:synthbass";
    static inline const juce::String builtInDrums = "builtin:drums";            // the 808 kit
    static inline const juce::String builtInDanceKit = "builtin:drums:dance";   // the other built-in kits
    static inline const juce::String builtInLoFiKit = "builtin:drums:lofi";     // (the same drum machine,
    static inline const juce::String builtInTrapKit = "builtin:drums:trap";     //  with other settings)
    // The Acoustic Kit: real recorded drums (an SFZ instrument installed with BandSketch,
    // see getAcousticKitFile). The 808 kit plays until it has loaded, or if it's missing.
    static inline const juce::String builtInAcousticKit = "builtin:drums:acoustic";
    static inline const juce::String userDrumKitPrefix = "drumkit:";
    static inline const juce::String songSamplerPrefix = "song:";

    // Documents\BandSketch\Drum Kits: the Acoustic Kit, and any drum kits you add.
    static juce::File getDrumKitsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("BandSketch").getChildFile ("Drum Kits");
    }
    static juce::File getAcousticKitFile()
    {
        return getDrumKitsFolder().getChildFile ("Acoustic Kit").getChildFile ("Acoustic Kit.sfz");
    }

    // Is it one of the built-in drum kits? Which one (DrumMachine808::Kit)?
    static bool isDrumKit (const juce::String& choice)
    {
        return choice == builtInDrums || choice.startsWith (builtInDrums + ":") || choice.startsWith (userDrumKitPrefix);
    }
    static int drumKitOf (const juce::String& choice)
    {
        return choice == builtInDanceKit ? DrumMachine808::kitDance
             : choice == builtInLoFiKit  ? DrumMachine808::kitLoFi
             : choice == builtInTrapKit  ? DrumMachine808::kitTrap
                                         : DrumMachine808::kit808;
    }
    juce::String instrumentChoice; // (UI thread only)

    // Which built-in sound plays (when no SFZ instrument is loaded).
    enum BuiltIn { simpleKeysSound, bass808Sound, drumsSound, sfzSound, electricPianoSound, softPadSound, synthBassSound };
    std::atomic<int> builtIn { simpleKeysSound };

    static int builtInOf (const juce::String& choice)
    {
        return choice == builtIn808           ? bass808Sound
             : choice == builtInElectricPiano ? electricPianoSound
             : choice == builtInSoftPad       ? softPadSound
             : choice == builtInSynthBass     ? synthBassSound
             : isDrumKit (choice)             ? drumsSound
                                              : simpleKeysSound;
    }
    bool isBass() const { const int sound = builtIn.load(); return sound == bass808Sound || sound == synthBassSound; }

    // --- The built-in sounds (audio thread, or while it's stopped) ---
    void prepareBuiltIns (double sampleRate)
    {
        simpleKeys.setCurrentPlaybackSampleRate (sampleRate);
        bass808.prepare (sampleRate);
        electricPiano.prepare (sampleRate);
        softPad.prepare (sampleRate);
        synthBass.prepare (sampleRate);
        drums.prepare (sampleRate);
    }
    // Plays the notes with one of them (`sound` is a BuiltIn). The buffer should be empty.
    void renderBuiltIn (int sound, juce::AudioBuffer<float>& buffer, int numSamples, const juce::MidiBuffer& notes)
    {
        switch (sound)
        {
            case bass808Sound:       bass808.render (buffer, 0, numSamples, notes); break;
            case drumsSound:         drums.render (buffer, 0, numSamples, notes); break;
            case electricPianoSound: electricPiano.render (buffer, 0, numSamples, notes); break;
            case softPadSound:       softPad.render (buffer, 0, numSamples, notes); break;
            case synthBassSound:     synthBass.render (buffer, 0, numSamples, notes); break;
            default:                 simpleKeys.renderNextBlock (buffer, notes, 0, numSamples); break;
        }
    }
    void silenceBuiltIns()
    {
        simpleKeys.allNotesOff (0, false);
        bass808.allNotesOff();
        electricPiano.allNotesOff();
        softPad.allNotesOff();
        synthBass.allNotesOff();
        drums.allNotesOff();
    }

    // The Acoustic Kit has no recorded cowbell, so it borrows the drum machine's.
    std::atomic<bool> borrowsCowbell { false };
    static constexpr float borrowedCowbellLevel = 0.42f; // just under the recorded snare, like on the 808 kit (see KitCheck)

    std::atomic<float> volume { 0.8f };
    std::atomic<float> pan { 0.0f }; // -1 = left, 0 = centre, +1 = right
    TrackAutomation volumeAutomation; // the volume curve (see Automation.h)
    bool showAutomation = false;      // UI: is the curve shown on the timeline (the A button)?
    bool folded = false;              // UI: shown at half height (the arrow next to its name)
    std::atomic<float> outputLevel { 0.0f }; // the loudest sample in the latest block (for the meter)
    int lastEngine = simpleKeysSound;         // what played last block (audio thread only)

    DrumGrooveSettings drummer; // the Drummer's style and sliders (Drums tracks; UI thread only)
    juce::String name; // e.g. "Piano" (UI thread only)
    juce::Colour colour { 0xff5c9ded }; // the header stripe and regions (UI thread only)
    int id = 0;        // tells tracks apart, even after one is deleted (UI thread only)
};

// All the instrument tracks in the song: a fixed-size array with a counter,
// for the same reason as AudioTrackList (the audio thread can loop over it safely).
struct InstrumentTrackList
{
    static constexpr int maxTracks = 8;

    int size() const                                   { return count.load(); }
    InstrumentTrack& operator[] (int index)             { return tracks[(size_t) index]; }
    const InstrumentTrack& operator[] (int index) const { return tracks[(size_t) index]; }

    std::array<InstrumentTrack, maxTracks> tracks;
    std::atomic<int> count { 0 };
};

constexpr int maxInstrumentTracks = InstrumentTrackList::maxTracks;
