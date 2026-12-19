#pragma once
// DrumGroove.h - the Drummer's brain: writes a drum part for you.
//
// It's a pattern generator, not an online AI. Each style has a few
// hand-written grooves (where the kick and snare go), and rules add the rest:
//
//   Simple <-> Busy  hats on quarters, 8ths or 16ths; extra kicks; quiet
//                    "ghost" notes on the snare; an open hat now and then
//   Hi-hat           or pick the hats yourself: every beat, 8ths, 16ths or off-beats
//   Soft <-> Loud    how hard everything is hit
//   Tempo            no 16th hats when the song is too fast for them
//   Swing            Shuffle has a triplet feel; Hip-Hop and Funk a little
//   Fills            a fill at the end of every 4 or 8 bars, then a crash
//   Humanising       small changes in how hard, and exactly when, each hit
//                    lands, so it doesn't sound like a machine gun
//
// Each style also has named grooves (`groove` 1, 2, ...): famous beats, played
// as written (see the list in DrumGroove.cpp), with the same fills and feel.
// Groove 0 is "Drummer's choice": the rules above.
//
// The same settings always give the same part. Change `variation` for a
// different take on the same style.
//
// It only uses plain C++ (no JUCE), and gives back simple DrumHits; the app
// turns those into an ordinary MIDI region. The keys are General MIDI drums
// (the same ones the 808 Drum Machine and the Step Sequencer use).

#include <vector>

struct DrumHit
{
    int noteNumber = 36;      // which drum (36 kick, 38 snare, 42 closed hat...)
    int velocity = 100;       // how hard (1-127)
    double startBeat = 0.0;   // in quarter notes, from the start of the part
    double lengthInBeats = 0.25;
};

struct DrumGrooveSettings
{
    enum class Style { rock, pop, hipHop, funk, ballad, dance, shuffle };
    static constexpr int numStyles = 7;

    Style style = Style::rock;
    int groove = 0;             // 0 = Drummer's choice; 1, 2... = a named groove of the style
    // How often the hi-hat plays. automatic: from Simple/Busy (or as a named groove
    // is written); the others replace the hats of any style or groove.
    enum class HiHat { automatic, quarters, eighths, sixteenths, offBeats };
    static constexpr int numHiHats = 5;

    float busy = 0.5f;          // 0 = simple, 1 = busy
    HiHat hiHat = HiHat::automatic;
    float loud = 0.6f;          // 0 = soft, 1 = loud
    int fillEvery = 4;          // a fill in the last bar of every 4 (or 8) bars; 0 = no fills
    int variation = 0;          // same number = same part
    double tempo = 120.0;       // beats per minute
    int timeSigNumerator = 4, timeSigDenominator = 4;
    bool crashAtStart = true;   // a crash cymbal on the very first beat

    // Following the song (filled in by the app each time it writes the drums):
    std::vector<int> sectionStartBars; // bars where a new section starts (0 = the first bar):
                                       // a fill in the bar before, a crash on its first beat
                                       // (BandSketch keeps this empty: phrases on a fixed 4-bar grid)
    int endingBar = 0;                 // the bar just after the song (= its length in bars): a fill
                                       // before it, then one big final hit on its first beat (0 = no ending)
};

namespace DrumGroove
{
    // Writes `numBars` bars of drums. The hits come back sorted by startBeat.
    std::vector<DrumHit> generate (const DrumGrooveSettings& settings, int numBars);

    const char* getStyleName (DrumGrooveSettings::Style style);
    const char* getStyleDescription (DrumGrooveSettings::Style style);

    // The named grooves of a style: groove 1 .. getNumGrooves (style).
    int getNumGrooves (DrumGrooveSettings::Style style);
    const char* getGrooveName (DrumGrooveSettings::Style style, int groove);        // "Boom Bap" (0: "Drummer's choice")
    const char* getGrooveDescription (DrumGrooveSettings::Style style, int groove); // "The classic 90s head-nod beat"

    // "Hi-hat: 1 2 3 4" (for the menu) and what it sounds like (for its tooltip).
    const char* getHiHatName (DrumGrooveSettings::HiHat hiHat);
    const char* getHiHatDescription (DrumGrooveSettings::HiHat hiHat);

    // A typical tempo for the style (for previews and suggestions).
    double getTypicalTempo (DrumGrooveSettings::Style style);

    // The General MIDI keys it uses.
    enum Key { kick = 36, rimShot = 37, snare = 38, clap = 39, lowTom = 41, closedHat = 42,
               midTom = 45, openHat = 46, highTom = 48, crash = 49 };
}
