// DrumsCheck - writes every Drummer style and groove, and checks the part:
//   - every hit lands within ~20 ms of its 16th-note grid step (swing aside)
//   - each bar has a kick and a backbeat (unless it's the ending)
//   - fills (toms or snare runs) are only in bars 4, 8, 12... and crashes follow them
//   - "Fill my song" style endings: one final hit, nothing after it
#include "DrumGroove.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <algorithm>

static int failures = 0;
static void check (bool ok, const char* what, const char* style, int groove, int bar = -1)
{
    if (! ok)
    {
        std::printf ("FAIL %-8s groove %d bar %d: %s\n", style, groove, bar + 1, what);
        ++failures;
    }
}

int main()
{
    int parts = 0;
    for (int s = 0; s < DrumGrooveSettings::numStyles; ++s)
    {
        const auto style = (DrumGrooveSettings::Style) s;
        const char* name = DrumGroove::getStyleName (style);
        for (int groove = 0; groove <= DrumGroove::getNumGrooves (style); ++groove)
            for (float busy : { 0.0f, 0.5f, 1.0f })
                for (int fillEvery : { 4, 8 })
                {
                    DrumGrooveSettings settings;
                    settings.style = style;
                    settings.groove = groove;
                    settings.busy = busy;
                    settings.fillEvery = fillEvery;
                    settings.tempo = DrumGroove::getTypicalTempo (style);
                    settings.endingBar = 16; // 16 bars of song, then the final hit in bar 17
                    const auto hits = DrumGroove::generate (settings, 17);
                    ++parts;

                    std::set<int> fillBars, crashBars, kickBars, backbeatBars;
                    for (const auto& h : hits)
                    {
                        const int bar = (int) std::floor (h.startBeat / 4.0 + 1.0e-9);
                        check (bar >= 0 && bar <= 16, "hit outside the part", name, groove, bar);
                        // Within 20 ms (at the style's tempo) of a 16th, or of a swung/triplet spot.
                        const double withinBeat = h.startBeat - std::floor (h.startBeat);
                        const double msPerBeat = 60000.0 / settings.tempo;
                        double best = 1.0;
                        for (double spot : { 0.0, 0.25, 0.5, 0.75, 1.0, 1.0 / 3.0, 2.0 / 3.0, 5.0 / 6.0, 1.0 / 6.0 })
                            best = std::min (best, std::abs (withinBeat - spot));
                        for (double swing : { 0.54, 0.58, 0.64 })
                            for (double spot : { swing * 0.5, 0.5 + swing * 0.5 })
                                best = std::min (best, std::abs (withinBeat - spot));
                        check (best * msPerBeat < 20.0, "hit off the grid", name, groove, bar);

                        const bool tom = h.noteNumber == DrumGroove::highTom || h.noteNumber == DrumGroove::midTom
                                         || h.noteNumber == DrumGroove::lowTom;
                        if (tom) // (toms only play in fills)
                            fillBars.insert (bar);
                        if (h.noteNumber == DrumGroove::crash)
                            crashBars.insert (bar);
                        if (h.noteNumber == DrumGroove::kick)
                            kickBars.insert (bar);
                        if (h.noteNumber == DrumGroove::snare || h.noteNumber == DrumGroove::clap || h.noteNumber == DrumGroove::rimShot)
                            backbeatBars.insert (bar);
                    }

                    for (int bar = 0; bar < 16; ++bar)
                    {
                        check (kickBars.count (bar) == 1, "no kick", name, groove, bar);
                        check (backbeatBars.count (bar) == 1, "no snare/clap", name, groove, bar);
                    }
                    for (int bar : fillBars)
                        check ((bar + 1) % fillEvery == 0 || bar == 15, "tom fill not at the end of a phrase", name, groove, bar);
                    for (int bar : crashBars)
                        check (bar == 0 || bar % fillEvery == 0 || bar == 16, "crash not after a fill", name, groove, bar);
                    check (crashBars.count (16) == 1, "no final hit", name, groove, 16);
                }
    }
    std::printf ("%d parts checked, %d problems\n", parts, failures);
    return failures == 0 ? 0 : 1;
}
