#include "DrumGroove.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <random>

// How it works, in short:
//   1. Build ONE bar of the groove on a grid of 1/16 notes ("steps"):
//      kick pattern + snare backbeat + hats (+ ghost notes when it's busy).
//   2. Repeat it for every bar, with a second kick pattern now and then,
//      an open hat, fills at the end of each phrase (and before each new
//      section of the song) with a crash after them, and an ending.
//   3. Turn steps into beats (swing moves the off-beats later), and
//      "humanise": nudge how hard and when each hit lands, a tiny bit.

namespace
{
    using Style = DrumGrooveSettings::Style;
    using HiHat = DrumGrooveSettings::HiHat;
    using namespace DrumGroove;

    // A kick pattern for one bar of 4/4: 16 steps, 'x' = kick.
    // `level`: 0 = simple, 1 = medium, 2 = busy.
    struct KickPattern { const char* steps; int level; };

    std::vector<KickPattern> getKickPatterns (Style style)
    {
        switch (style)
        {
            case Style::rock:    return { { "x.......x.......", 0 }, { "x.......x.x.....", 0 }, { "x......xx.......", 1 },
                                          { "x.x.....x.x.....", 1 }, { "x.......x.x...x.", 2 }, { "x..x....x.x.....", 2 } };
            case Style::pop:     return { { "x.......x.......", 0 }, { "x.......x.....x.", 0 }, { "x.....x.x.......", 1 },
                                          { "x..x....x.x.....", 1 }, { "x..x..x.x.....x.", 2 }, { "x.....x.x.x.....", 2 } };
            case Style::hipHop:  return { { "x.........x.....", 0 }, { "x.......x.x.....", 0 }, { "x......x..x.....", 1 },
                                          { "x.x.......x..x..", 1 }, { "x..x......x..x..", 2 }, { "x.x....x..x.....", 2 } };
            case Style::funk:    return { { "x.....x...x.....", 0 }, { "x..x......x.....", 0 }, { "x..x..x...x.....", 1 },
                                          { "x.x...x..x......", 1 }, { "x..x..x...x..x..", 2 }, { "x.x....x..x..x..", 2 } };
            case Style::ballad:  return { { "x.......x.......", 0 }, { "x.........x.....", 0 }, { "x......xx.......", 1 },
                                          { "x.......x.x.....", 1 }, { "x..x......x.....", 2 }, { "x.......x.x...x.", 2 } };
            case Style::dance:   return { { "x...x...x...x...", 0 }, { "x...x...x...x...", 1 },
                                          { "x...x...x...x...", 2 }, { "x...x...x..xx...", 2 } };
            case Style::shuffle: return { { "x.......x.......", 0 }, { "x.......x.x.....", 0 }, { "x.x.....x.x.....", 1 },
                                          { "x.....x.x.......", 1 }, { "x.x.....x.x...x.", 2 }, { "x.....x.x.x.....", 2 } };
        }
        return { { "x.......x.......", 0 } };
    }

    // ---- Named grooves --------------------------------------------------------
    // Famous beats, one character per 1/16 step: 16 characters for a one-bar
    // groove, 32 for a two-bar one. The rhythms are written from how drummers
    // usually teach these grooves (no recordings are used).
    //   kick:  x hit, X accent
    //   snare: x hit, X accent, g ghost note, c clap, r rim shot
    //   hats:  x closed, X closed accent, o open
    //   toms:  h high, m mid, l low (upper case = accent)
    // (New grooves go at the END of their style's list: songs save a groove by its number.)
    struct NamedGroove
    {
        Style style;
        const char* name;
        const char* description;
        double swing;  // 16th-note swing: 0.5 = straight (ignored by Shuffle: always triplets)
        const char* kick;
        const char* snare;
        const char* hats;
        const char* toms;
    };

    const NamedGroove namedGrooves[] =
    {
        // Hip-Hop
        { Style::hipHop, "Boom Bap", "The classic 90s head-nod beat", 0.58,
          "x......x..x.....", "....x.......x...", "x.x.x.x.x.x.x.x.", "" },
        { Style::hipHop, "Funky Break", "Like 'Impeach the President', with the hat lift", 0.54,
          "x......xx.....x.", "....x.......x...", "x.x.x.x.x.x.x.o.", "" },
        { Style::hipHop, "Lazy Swing", "Laid back, way behind the beat", 0.64,
          "x.........x..x..", "....x.......x..g", "x.x.x.x.x.x.x.x.", "" },
        { Style::hipHop, "Trap", "Half-time clap, rolling hats", 0.5,
          "x......x.......x", "........c.......", "XxxxXxxxXxxxXxxx", "" },

        // Rock
        { Style::rock, "Heavy Stomp", "Like 'When the Levee Breaks': big and slow", 0.5,
          "xx.....x..x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "" },
        { Style::rock, "Stomp Clap", "Like 'We Will Rock You': stomp, stomp, clap", 0.5,
          "x.x.....x.x.....", "....c.......c...", "", "" },
        { Style::rock, "Straight 8ths", "Like AC/DC: simple and driving", 0.5,
          "x.......x.x.....", "....X.......X...", "X.x.X.x.X.x.X.x.", "" },

        // Pop
        { Style::pop, "Billie Jean", "Like 'Billie Jean': steady and tight", 0.5,
          "x.......x.......", "....x.......x...", "x.x.x.x.x.x.x.x.", "" },
        { Style::pop, "Motown", "60s soul: snare on every beat", 0.5,
          "x.x.....x.x.....", "x...X...x...X...", "x.x.x.x.x.x.x.x.", "" },

        // Funk
        { Style::funk, "Funky Drummer", "Like Clyde Stubblefield's famous break", 0.54,
          "x.x.......x..x..", "....x..g.g..x..g", "xxxxxxoxxxxxxxxx", "" },

        // Ballad
        { Style::ballad, "Power Ballad", "Big and slow, like an 80s anthem", 0.5,
          "x.......x.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", "" },

        // Dance
        { Style::dance, "Breakbeat", "Like the 'Amen' break (jungle, drum & bass)", 0.5,
          "x.x.......xx....x.x.......x.....", "....x..x.x..x..x....x..x.x....x.",
          "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", "" },
        { Style::dance, "Disco", "Open hats on the off-beats", 0.5,
          "x...x...x...x...", "....x.......x...", "x.o.x.o.x.o.x.o.", "" },

        // Shuffle
        { Style::shuffle, "Half-Time Shuffle", "Like 'Rosanna': ghost notes in a triplet feel", 0.5,
          "x.........x.x...", ".g...g..X....g..", "x.x.x.x.x.x.x.x.", "" },
    };

    const NamedGroove* findNamedGroove (Style style, int groove)
    {
        int n = 0;
        for (const auto& g : namedGrooves)
            if (g.style == style && ++n == groove)
                return &g;
        return nullptr;
    }

    // Fills, one character per 1/16 step: S snare, H high tom, M mid tom,
    // L low tom, K kick, . nothing. One beat long, or two beats long.
    const std::vector<const char*> oneBeatFills { "SSSS", "S.SS", "S.S.", "SSHL", "HHLL" };
    const std::vector<const char*> twoBeatFills { "S.S.SSSS", "SSHHMMLL", "S..S..SS", "SSSSHHLL",
                                                  "S.SSH.ML", "K.S.KSSS", "SS.HH.LL", "S.S.H.L." };

    int fillKey (char c)
    {
        switch (c)
        {
            case 'S': return snare;
            case 'H': return highTom;
            case 'M': return midTom;
            case 'L': return lowTom;
            case 'K': return kick;
            default:  return -1;
        }
    }

    // One hit on the grid, before it's turned into beats.
    struct StepHit { int step; int noteNumber; int velocity; };

    class Generator
    {
    public:
        Generator (const DrumGrooveSettings& s, int bars)
            : settings (s), numBars (bars),
              busy (std::clamp (s.busy, 0.0f, 1.0f)), loud (std::clamp (s.loud, 0.0f, 1.0f)),
              level (busy < 0.34f ? 0 : (busy < 0.67f ? 1 : 2)),
              pick ((unsigned) (s.variation * 7919 + (int) s.style * 104729 + 17)),
              human ((unsigned) (s.variation * 31337 + (int) s.style * 271 + 3))
        {
            numerator = std::max (1, s.timeSigNumerator);
            denominator = s.timeSigDenominator == 8 || s.timeSigDenominator == 2 ? s.timeSigDenominator : 4;
            quarterNotesPerBar = numerator * 4.0 / denominator;
            stepsPerBar = std::max (2, (int) std::lround (quarterNotesPerBar * 4.0));
            isFourFour = numerator == 4 && denominator == 4;

            // Base loudness: soft = 58, loud = 115 (ballads a touch softer).
            base = 58 + (int) std::lround (loud * 57.0f) - (s.style == Style::ballad ? 6 : 0);

            named = isFourFourMeter (s) ? findNamedGroove (s.style, s.groove) : nullptr;

            // Swing: Shuffle swings the 8ths into a triplet feel; Hip-Hop and Funk swing their 16ths a little.
            swing8 = s.style == Style::shuffle ? 2.0 / 3.0 : 0.5;
            swing16 = s.style == Style::hipHop ? 0.58 : (s.style == Style::funk ? 0.54 : 0.5);
            if (named != nullptr)
                swing16 = named->swing;
            if (denominator == 8)
                swing8 = swing16 = 0.5;

            // 16th-note hats only when there's time to play them (drum machines don't care).
            const double fastest = (s.style == Style::funk || s.style == Style::hipHop) ? 125.0 : 112.0;
            sixteenthsOk = s.style != Style::shuffle && (s.style == Style::dance || s.tempo <= fastest);
        }

        std::vector<DrumHit> run()
        {
            std::vector<DrumHit> hits;
            if (numBars <= 0)
                return hits;

            // The groove: a main bar, and a second one for variety when it's busier.
            std::vector<StepHit> mainBar, altBar;
            if (named != nullptr)
            {
                // A named groove, as written (bar 2 of a two-bar groove alternates with bar 1).
                mainBar = buildNamedBar (0);
                altBar = buildNamedBar (1);
            }
            else if (isFourFour)
            {
                auto patterns = getKickPatterns (settings.style);
                std::vector<KickPattern> candidates;
                for (auto& p : patterns)
                    if (p.level == level)
                        candidates.push_back (p);
                if (candidates.empty())
                    candidates = patterns;

                const auto first = (size_t) (std::abs (settings.variation) % (int) candidates.size());
                const auto second = (first + 1) % candidates.size();
                chooseGhostNotes();
                mainBar = buildFourFourBar (candidates[first].steps);
                altBar = buildFourFourBar (candidates[second].steps);
            }
            else
            {
                mainBar = altBar = buildOtherMeterBar();
            }

            // Hats you picked yourself replace the groove's own.
            if (settings.hiHat != HiHat::automatic)
                for (auto* b : { &mainBar, &altBar })
                    replaceHats (*b);

            // The song's sections, and its ending (if it's in this part).
            std::vector<bool> sectionStarts ((size_t) numBars + 1, false);
            for (int bar : settings.sectionStartBars)
                if (bar > 0 && bar <= numBars)
                    sectionStarts[(size_t) bar] = true;
            const int lastBar = settings.endingBar; // the final hit's bar (just after the song)
            const bool hasEnding = lastBar >= 1 && lastBar < numBars;

            int sectionBegin = 0;
            bool previousBarHadFill = false;

            for (int bar = 0; bar < numBars; ++bar)
            {
                if (hasEnding && bar > lastBar)
                    break; // the song has ended

                if (sectionStarts[(size_t) bar])
                    sectionBegin = bar; // phrases count from the start of each section

                if (hasEnding && bar == lastBar)
                {
                    // The ending: one big hit (crash, kick and snare together), left to ring.
                    for (int key : { (int) crash, (int) kick, (int) snare })
                        hits.push_back (toDrumHit ({ 0, key, base + 14 }, bar));
                    break;
                }

                // A drummer's phrase: the same groove for 3 bars, a variation in the 3rd
                // when it's busier, and a fill in the last bar. A fill also comes just
                // before a new section, and before the ending.
                const int phraseLength = settings.fillEvery > 0 ? settings.fillEvery : 4;
                const int barInPhrase = (bar - sectionBegin) % phraseLength;
                auto barHits = named != nullptr ? (bar % 2 == 1 ? altBar : mainBar)
                                                : ((level >= 1 && barInPhrase == 2) ? altBar : mainBar);

                const bool beforeSection = sectionStarts[(size_t) bar + 1];
                const bool beforeEnding = hasEnding && bar == lastBar - 1;
                // (No phrase fill if a section or the ending follows right after: no two fills in a row.)
                const bool soonAfter = (bar + 2 <= numBars && sectionStarts[(size_t) bar + 2])
                                       || (hasEnding && bar == lastBar - 2);
                const bool endOfPhrase = (bar + 1 - sectionBegin) % phraseLength == 0 && ! soonAfter;
                const bool fillHere = settings.fillEvery > 0 && numBars > 1
                                      && (beforeSection || beforeEnding || endOfPhrase);
                const bool crashHere = (bar == 0 && settings.crashAtStart)
                                       || (bar > 0 && sectionStarts[(size_t) bar])
                                       || (bar > 0 && previousBarHadFill);
                previousBarHadFill = fillHere && bar + 1 < numBars;

                // Busy: an open hat on the "and" of the last beat, every other bar (not before a fill).
                // (Not when you picked the hats: you get exactly what you asked for.)
                if (level == 2 && isFourFour && settings.style != Style::ballad && settings.style != Style::dance
                    && settings.hiHat == HiHat::automatic && bar % 2 == 1 && ! fillHere)
                    for (auto& h : barHits)
                        if (h.step == 14 && h.noteNumber == closedHat)
                        {
                            h.noteNumber = openHat;
                            h.velocity = base - 12;
                        }

                if (fillHere)
                    addFill (barHits);

                if (crashHere)
                {
                    // The crash replaces the hat on beat 1, and gets a kick under it.
                    std::erase_if (barHits, [] (const StepHit& h)
                                   { return h.step == 0 && (h.noteNumber == closedHat || h.noteNumber == openHat); });
                    barHits.push_back ({ 0, crash, base + 6 });
                    if (std::none_of (barHits.begin(), barHits.end(), [] (const StepHit& h) { return h.step == 0 && h.noteNumber == kick; }))
                        barHits.push_back ({ 0, kick, base + 6 });
                }

                for (const auto& h : barHits)
                    hits.push_back (toDrumHit (h, bar));
            }

            std::sort (hits.begin(), hits.end(), [] (const DrumHit& a, const DrumHit& b) { return a.startBeat < b.startBeat; });
            return hits;
        }

    private:
        const DrumGrooveSettings& settings;
        const int numBars;
        const float busy, loud;
        const int level;
        std::mt19937 pick, human; // two separate dice: one for choices, one for humanising

        int numerator = 4, denominator = 4, stepsPerBar = 16, base = 90;
        double quarterNotesPerBar = 4.0, swing8 = 0.5, swing16 = 0.5;
        bool isFourFour = true, sixteenthsOk = true;
        std::vector<int> ghostSteps;
        const NamedGroove* named = nullptr;

        static bool isFourFourMeter (const DrumGrooveSettings& s)
        {
            return s.timeSigNumerator == 4 && s.timeSigDenominator == 4;
        }

        // One bar of a named groove. Simple: no ghost notes, and 8th-note hats.
        std::vector<StepHit> buildNamedBar (int barOfGroove)
        {
            std::vector<StepHit> bar;
            auto lane = [&] (const char* steps, auto&& add)
            {
                const int length = (int) std::strlen (steps);
                if (length == 0)
                    return;
                const int offset = length >= 32 ? (barOfGroove % 2) * 16 : 0;
                for (int step = 0; step < 16 && offset + step < length; ++step)
                    if (steps[offset + step] != '.')
                        add (step, steps[offset + step]);
            };

            lane (named->kick, [&] (int step, char c)
            {
                bar.push_back ({ step, kick, base + (c == 'X' ? 12 : 6) - (step % 4 == 0 ? 0 : 6) });
            });
            lane (named->snare, [&] (int step, char c)
            {
                if (c == 'g')
                {
                    if (level >= 1)
                        bar.push_back ({ step, snare, 22 + (int) std::lround (loud * 18.0f) });
                    return;
                }
                const int key = c == 'c' ? clap : (c == 'r' ? rimShot : snare);
                bar.push_back ({ step, key, base + (c == 'X' ? 12 : 8) });
            });
            const bool sixteenthHats = std::strlen (named->hats) > 0
                                       && std::count (named->hats, named->hats + std::strlen (named->hats), 'x') > 10;
            lane (named->hats, [&] (int step, char c)
            {
                if (level == 0 && sixteenthHats && step % 2 == 1)
                    return; // simple: 8ths instead of 16ths
                const int accent = c == 'X' ? 4 : (step % 4 == 0 ? 8 : (step % 2 == 0 ? 20 : 30));
                bar.push_back ({ step, c == 'o' ? openHat : closedHat, base - (c == 'o' ? 12 : accent) });
            });
            lane (named->toms, [&] (int step, char c)
            {
                const char lower = (char) std::tolower (c);
                const int key = lower == 'h' ? highTom : (lower == 'm' ? midTom : lowTom);
                bar.push_back ({ step, key, base - (std::isupper ((unsigned char) c) ? 8 : 20) });
            });
            return bar;
        }

        int randomInt (std::mt19937& dice, int lowest, int highest)
        {
            return std::uniform_int_distribution<int> (lowest, highest) (dice);
        }

        // ---- 4/4 ----------------------------------------------------------

        std::vector<StepHit> buildFourFourBar (const char* kickSteps)
        {
            std::vector<StepHit> bar;
            const auto style = settings.style;

            for (int step = 0; step < 16; ++step)
                if (kickSteps[step] == 'x')
                    bar.push_back ({ step, kick, base + 6 - (step % 4 == 0 ? 0 : 6) });

            // The backbeat: beats 2 and 4. A ballad starts on the rim; dance music claps.
            const int backbeatKey = style == Style::dance ? clap
                                  : (style == Style::ballad && level == 0) ? rimShot : snare;
            for (int step : { 4, 12 })
            {
                bar.push_back ({ step, backbeatKey, base + 8 });
                if (style == Style::hipHop && loud > 0.7f)
                    bar.push_back ({ step, clap, base });      // a clap on top, when it's loud
            }

            for (int step : ghostSteps)
                bar.push_back ({ step, snare, 22 + (int) std::lround (loud * 18.0f) });

            addHats (bar);
            return bar;
        }

        void addHats (std::vector<StepHit>& bar)
        {
            const auto style = settings.style;

            if (style == Style::dance)
            {
                // Open hats on the off-beats; busier adds closed hats in between.
                for (int step = 0; step < 16; ++step)
                {
                    if (step % 4 == 2)
                        bar.push_back ({ step, openHat, base - 14 });
                    else if (level >= 1 && (level == 2 || step % 2 == 1))
                        bar.push_back ({ step, closedHat, base - (step % 4 == 0 ? 18 : 30) });
                }
                return;
            }

            int spacing = 2; // 8ths
            if (level == 0 && style == Style::ballad)
                spacing = 4; // quarters
            else if (level == 2 && sixteenthsOk)
                spacing = 1; // 16ths

            for (int step = 0; step < 16; step += spacing)
            {
                const int accent = step % 4 == 0 ? 8 : (step % 2 == 0 ? 20 : 30);
                bar.push_back ({ step, closedHat, base - accent });
            }
        }

        // The Hi-hat menu: takes out the groove's hats and plays the ones you picked.
        //   every beat   1   2   3   4         (in 6/8 and other x/8 meters: every 8th)
        //   8ths         1 & 2 & 3 & 4 &
        //   16ths        1 e & a 2 e & a ...
        //   off-beats    the "&"s only, on an open hat
        void replaceHats (std::vector<StepHit>& bar) const
        {
            std::erase_if (bar, [] (const StepHit& h) { return h.noteNumber == closedHat || h.noteNumber == openHat; });

            const int beatSteps = denominator == 8 ? 2 : 4;
            for (int step = 0; step < stepsPerBar; ++step)
            {
                const int accent = step % 4 == 0 ? 8 : (step % 2 == 0 ? 20 : 30);
                switch (settings.hiHat)
                {
                    case HiHat::quarters:
                        if (step % beatSteps == 0)
                            bar.push_back ({ step, closedHat, base - 8 });
                        break;
                    case HiHat::eighths:
                        if (step % 2 == 0)
                            bar.push_back ({ step, closedHat, base - accent });
                        break;
                    case HiHat::sixteenths:
                        bar.push_back ({ step, closedHat, base - accent });
                        break;
                    case HiHat::offBeats:
                        if (step % 4 == 2)
                            bar.push_back ({ step, openHat, base - 14 });
                        break;
                    case HiHat::automatic:
                        break;
                }
            }
        }

        // Quiet snare notes between the main hits: the "feel" of funk and hip-hop.
        void chooseGhostNotes()
        {
            const auto style = settings.style;
            if (level < 2 || style == Style::ballad || style == Style::dance)
                return;
            if (style == Style::rock && settings.tempo > 120.0)
                return;

            std::vector<int> candidates = style == Style::shuffle ? std::vector<int> { 6, 10, 14 }
                                        : sixteenthsOk ? std::vector<int> { 3, 6, 7, 9, 10, 11, 14, 15 }
                                                       : std::vector<int> { 2, 6, 10, 14 };
            const float chance = (style == Style::funk ? 0.55f : 0.3f) * (0.6f + busy * 0.4f);

            for (int step : candidates)
                if (std::uniform_real_distribution<float> (0.0f, 1.0f) (pick) < chance)
                    ghostSteps.push_back (step);

            if (ghostSteps.empty())
                ghostSteps.push_back (candidates[(size_t) randomInt (pick, 0, (int) candidates.size() - 1)]);
        }

        // ---- 3/4, 6/8 and other meters: a simpler groove ------------------------

        std::vector<StepHit> buildOtherMeterBar()
        {
            std::vector<StepHit> bar;

            if (denominator != 8)
            {
                // Counted in quarter notes (3/4, 2/4, 5/4...): kick on 1 (and 3), snare on the even beats.
                for (int beat = 0; beat < numerator; ++beat)
                {
                    const int step = beat * 4;
                    if (beat == 0 || (beat == 2 && numerator >= 4))
                        bar.push_back ({ step, kick, base + 6 });
                    else if (numerator == 3)
                        bar.push_back ({ step, snare, base - 4 }); // a waltz: "boom, chick, chick"
                    else if (beat % 2 == 1)
                        bar.push_back ({ step, snare, base + 8 });
                }
                if (level == 2)
                    bar.push_back ({ stepsPerBar - 2, kick, base });
            }
            else
            {
                // Counted in 8ths (6/8, 7/8...): groups of 3 (or 2s and a 3), kick and snare taking turns.
                std::vector<int> groupStarts;
                if (numerator % 3 == 0)
                    for (int e = 0; e < numerator; e += 3)
                        groupStarts.push_back (e * 2);
                else
                {
                    int e = 0;
                    while (numerator - e > 3) { groupStarts.push_back (e * 2); e += 2; }
                    groupStarts.push_back (e * 2);
                }
                for (size_t g = 0; g < groupStarts.size(); ++g)
                    bar.push_back ({ groupStarts[g], g % 2 == 0 ? kick : snare, base + (g % 2 == 0 ? 6 : 8) });
                if (level == 2)
                    bar.push_back ({ stepsPerBar - 2, kick, base - 4 });
            }

            // Hats on every 8th (16ths when it's busy and slow enough).
            const int spacing = (level == 2 && sixteenthsOk && denominator == 4) ? 1 : 2;
            for (int step = 0; step < stepsPerBar; step += spacing)
                bar.push_back ({ step, closedHat, base - (step % 4 == 0 ? 8 : (step % 2 == 0 ? 20 : 30)) });

            return bar;
        }

        // ---- Fills and turning steps into beats --------------------------------

        void addFill (std::vector<StepHit>& bar)
        {
            // Simple = one beat; medium and busy = two beats.
            const auto& choices = level == 0 ? oneBeatFills : twoBeatFills;
            const int numChoices = level == 1 ? std::min (5, (int) choices.size()) : (int) choices.size();
            const char* fill = choices[(size_t) randomInt (pick, 0, numChoices - 1)];
            const int length = (int) std::strlen (fill);
            const int fillStart = std::max (0, stepsPerBar - length);

            // The groove stops where the fill starts.
            std::erase_if (bar, [fillStart] (const StepHit& h) { return h.step >= fillStart; });

            for (int i = 0; i < length && fillStart + i < stepsPerBar; ++i)
            {
                const int key = fillKey (fill[i]);
                const int step = fillStart + i;
                if (key < 0 || (settings.style == Style::shuffle && step % 2 == 1)) // (shuffle fills stay on the 8ths)
                    continue;
                // It builds up: softer at the start, harder at the end.
                const int velocity = base - 14 + (int) std::lround (22.0 * i / std::max (1, length - 1));
                bar.push_back ({ step, key, velocity });
            }
        }

        double stepToBeat (int step) const
        {
            if (denominator == 8)
                return step * 0.25;

            const int beat = step / 4, within = step % 4;
            double position = within * 0.25;
            if (swing8 > 0.5)
            {
                // Swung 8ths: the "and" moves later (to the last third of the beat, for a shuffle).
                if (within == 2)      position = swing8;
                else if (within == 1) position = swing8 * 0.5;
                else if (within == 3) position = swing8 + (1.0 - swing8) * 0.5;
            }
            else if (swing16 > 0.5 && within % 2 == 1)
            {
                position = (within - 1) * 0.25 + swing16 * 0.5;
            }
            return beat + position;
        }

        DrumHit toDrumHit (const StepHit& h, int bar)
        {
            // Humanising: hats and snares drift a little; the kick stays tighter.
            const double spread = h.noteNumber == kick ? 0.003 : 0.006;
            double nudge = std::normal_distribution<double> (0.0, spread) (human);
            nudge = std::clamp (nudge, -2.5 * spread, 2.5 * spread);
            if (h.step == 0)
                nudge = std::abs (nudge) * 0.5; // never before the bar line: it'd fall into the previous region

            const bool isHat = h.noteNumber == closedHat || h.noteNumber == openHat;
            const int velocityNudge = randomInt (human, isHat ? -6 : -4, isHat ? 6 : 4);

            DrumHit hit;
            hit.noteNumber = h.noteNumber;
            hit.velocity = std::clamp (h.velocity + velocityNudge, 1, 127);
            hit.startBeat = std::max (0.0, bar * quarterNotesPerBar + stepToBeat (h.step) + nudge);
            hit.lengthInBeats = 0.25;
            return hit;
        }
    };
}

std::vector<DrumHit> DrumGroove::generate (const DrumGrooveSettings& settings, int numBars)
{
    return Generator (settings, numBars).run();
}

const char* DrumGroove::getStyleName (DrumGrooveSettings::Style style)
{
    switch (style)
    {
        case Style::rock:    return "Rock";
        case Style::pop:     return "Pop";
        case Style::hipHop:  return "Hip-Hop";
        case Style::funk:    return "Funk";
        case Style::ballad:  return "Ballad";
        case Style::dance:   return "Dance";
        case Style::shuffle: return "Shuffle";
    }
    return "";
}

const char* DrumGroove::getStyleDescription (DrumGrooveSettings::Style style)
{
    switch (style)
    {
        case Style::rock:    return "Straight, solid backbeat";
        case Style::pop:     return "Bouncy, modern pop groove";
        case Style::hipHop:  return "Laid-back boom bap";
        case Style::funk:    return "Syncopated, with ghost notes";
        case Style::ballad:  return "Gentle and spacious";
        case Style::dance:   return "Four on the floor";
        case Style::shuffle: return "Swung blues / shuffle feel";
    }
    return "";
}

const char* DrumGroove::getHiHatName (DrumGrooveSettings::HiHat hiHat)
{
    switch (hiHat)
    {
        case DrumGrooveSettings::HiHat::automatic:  return "Hi-hat: Auto";
        case DrumGrooveSettings::HiHat::quarters:   return "Hi-hat: 1 2 3 4";
        case DrumGrooveSettings::HiHat::eighths:    return "Hi-hat: 8ths";
        case DrumGrooveSettings::HiHat::sixteenths: return "Hi-hat: 16ths";
        case DrumGrooveSettings::HiHat::offBeats:   return "Hi-hat: Off-beats";
    }
    return "";
}

const char* DrumGroove::getHiHatDescription (DrumGrooveSettings::HiHat hiHat)
{
    switch (hiHat)
    {
        case DrumGrooveSettings::HiHat::automatic:  return "The drummer decides (from Simple/Busy and the beat)";
        case DrumGrooveSettings::HiHat::quarters:   return "Every beat: 1, 2, 3, 4. Calm and spacious";
        case DrumGrooveSettings::HiHat::eighths:    return "1 & 2 & 3 & 4 &. The standard rock and pop beat";
        case DrumGrooveSettings::HiHat::sixteenths: return "1 e & a 2 e & a. Busy and driving";
        case DrumGrooveSettings::HiHat::offBeats:   return "Open hat on every \"&\". The disco and dance sound";
    }
    return "";
}

double DrumGroove::getTypicalTempo (DrumGrooveSettings::Style style)
{
    switch (style)
    {
        case Style::rock:    return 112.0;
        case Style::pop:     return 100.0;
        case Style::hipHop:  return 90.0;
        case Style::funk:    return 100.0;
        case Style::ballad:  return 72.0;
        case Style::dance:   return 124.0;
        case Style::shuffle: return 96.0;
    }
    return 120.0;
}

int DrumGroove::getNumGrooves (DrumGrooveSettings::Style style)
{
    int n = 0;
    for (const auto& g : namedGrooves)
        if (g.style == style)
            ++n;
    return n;
}

const char* DrumGroove::getGrooveName (DrumGrooveSettings::Style style, int groove)
{
    if (auto* g = findNamedGroove (style, groove))
        return g->name;
    return "Drummer's choice";
}

const char* DrumGroove::getGrooveDescription (DrumGrooveSettings::Style style, int groove)
{
    if (auto* g = findNamedGroove (style, groove))
        return g->description;
    return "Made up for your song from the Simple/Busy setting";
}
