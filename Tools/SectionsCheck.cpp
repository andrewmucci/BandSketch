// SectionsCheck - a small developer tool (not part of the app): checks that moving,
// copying and deleting a section of a song (see SongSections.h) keeps the sound, the
// notes and the volume of every track exactly right.
//
//   SectionsCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/SongSections.h"
#include <iostream>

namespace
{
    constexpr double testRate = 48000.0, bpm = 120.0, spb = testRate * 60.0 / bpm; // 24000 samples per beat
    int failures = 0;

    void check (bool ok, const char* what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    // A clip whose every sample says where it is (from 0.1 up, so silence is different).
    std::shared_ptr<const AudioClip> makeClip (double beats)
    {
        juce::AudioBuffer<float> audio (1, (int) (beats * spb));
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, 0.1f + (float) (i / 1.0e7));
        return std::make_shared<const AudioClip> (std::move (audio), testRate);
    }

    // What a track really sounds like, from the app's own playback code.
    std::vector<float> render (const std::vector<AudioRegion>& regions, double beats)
    {
        auto track = std::make_unique<AudioTrack>();
        track->setRegions (regions);
        const int total = (int) (beats * spb), block = 480;
        std::vector<float> out;
        juce::AudioBuffer<float> buffer (1, block);
        for (int start = 0; start < total; start += block)
        {
            buffer.clear();
            track->addPlayback (buffer, 0, block, start / spb, spb, testRate);
            out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);
        }
        out.resize ((size_t) total);
        return out;
    }

    // The same edit done the simple way: on the finished sound itself.
    std::vector<float> rearrangeSound (const std::vector<float>& sound, const SongSections::Pieces& pieces, double beats)
    {
        std::vector<float> out;
        for (const auto& p : pieces)
            for (double b = p.from * spb; b < juce::jmin (p.to * spb, (double) sound.size()); b += 1.0)
                out.push_back (sound[(size_t) b]);
        out.resize ((size_t) (beats * spb), 0.0f);
        return out;
    }

    // Equal, apart from the 3 ms fades next to the joins.
    bool soundsTheSame (const std::vector<float>& a, const std::vector<float>& b, const SongSections::Pieces& pieces)
    {
        std::vector<double> joins { 0.0 }; // (the song can start with a cut, too)
        double at = 0.0;
        for (const auto& p : pieces)
            joins.push_back (at += p.to - p.from);
        int different = 0;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::abs (a[i] - b[i]) > 1.0e-5f
                 && std::none_of (joins.begin(), joins.end(), [&] (double j) { return std::abs (j * spb - (double) i) <= 150.0; }))
                ++different;
        return different == 0;
    }

    MidiRegion makeNotes (double start, double length, const std::vector<double>& beats)
    {
        MidiRegion region;
        region.startBeat = start;
        region.length = length;
        MidiNotes notes;
        for (const double b : beats)
            notes.push_back ({ 36, 100, b - start, 0.25 });
        region.notes = std::make_shared<const MidiNotes> (notes);
        return region;
    }

    std::vector<double> played (const std::vector<MidiRegion>& regions) // when each note plays, like MidiTrack::addPlayback
    {
        std::vector<double> result;
        for (const auto& r : regions)
            for (const auto& note : *r.notes)
                if (note.startBeat >= r.contentOffset && r.getNoteStart (note) < r.getEndBeat())
                    result.push_back (r.getNoteStart (note));
        std::sort (result.begin(), result.end());
        return result;
    }

    bool near (const std::vector<double>& a, const std::vector<double>& b)
    {
        return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (double x, double y) { return std::abs (x - y) < 1.0e-6; });
    }

    template <typename Region> bool idsAreDifferent (const std::vector<Region>& regions)
    {
        RegionGroup::Ids ids;
        for (const auto& r : regions) ids.insert (r.id);
        return ids.size() == regions.size();
    }

    std::vector<MidiRegion> rearrangeNotes (const std::vector<MidiRegion>& r, const SongSections::Pieces& p)
    {
        return SongSections::rearrange (r, p, [] (const MidiRegion& region, const SongSections::Piece& piece) { return SongSections::getPart (region, piece); });
    }

    SongSection make (const char* name, double start, double length)
    {
        SongSection s; s.name = name; s.start = start; s.length = length; return s;
    }
}

int main()
{
    using namespace SongSections;

    std::cout << "Recordings, compared sample by sample:\n";
    {
        // One long take, a gap, a trimmed one with fades, and one starting between beats.
        const auto clip = makeClip (20.0);
        std::vector<AudioRegion> song (3);
        for (auto& r : song) r.clip = clip;
        song[0].startBeat = 0.0;   song[0].length = (juce::int64) (9 * spb);
        song[1].startBeat = 10.0;  song[1].length = (juce::int64) (6 * spb); song[1].clipOffset = 5000; song[1].fadeIn = 6000; song[1].fadeOut = 9000;
        song[2].startBeat = 16.37; song[2].length = (juce::int64) (7 * spb); song[2].clipOffset = 70000;
        const auto before = render (song, 40.0);

        const auto test = [&] (const Pieces& pieces, const char* what)
        {
            const auto after = rearrange (song, pieces, [] (const AudioRegion& r, const Piece& p) { return getPart (r, p, spb); });
            check (soundsTheSame (render (after, 40.0), rearrangeSound (before, pieces, 40.0), pieces) && idsAreDifferent (after), what);
        };
        test (move (12.0, 20.0, 4.0), "moving a part earlier");
        test (move (4.0, 8.0, 20.0), "moving a part later");
        test (move (4.0, 8.0, 0.0), "moving a part to the very start");
        test (copyTo (4.0, 12.0, 12.0), "a copy right after itself");
        test (copyTo (4.0, 12.0, 24.0), "a copy at the end of the song");
        test (remove (4.0, 12.0), "deleting a part");
        test (remove (0.0, 8.0), "deleting the first part");

        const auto there = rearrange (song, move (12.0, 16.0, 4.0), [] (const AudioRegion& r, const Piece& p) { return getPart (r, p, spb); });
        check (there.size() >= 4 && std::any_of (there.begin(), there.end(), [] (const AudioRegion& r) { return r.fadeIn == (juce::int64) (fadeSeconds * testRate); }),
               "a cut gets a tiny fade, so it can't click");

        auto almost = song;
        almost[0].length = (juce::int64) (8 * spb) + 40; // (rounding: 40 samples into the next part)
        const auto moved = rearrange (almost, move (8.0, 16.0, 0.0), [] (const AudioRegion& r, const Piece& p) { return getPart (r, p, spb); });
        check (std::none_of (moved.begin(), moved.end(), [] (const AudioRegion& r) { return r.length < 480; }), "no tiny leftover slivers");
    }

    std::cout << "Other takes come along:\n";
    {
        AudioRegion r;
        r.clip = makeClip (16.0);
        r.length = (juce::int64) (8 * spb);
        r.takes = { { r.clip, 0 }, { r.clip, (juce::int64) (8 * spb) } };
        auto after = rearrange (std::vector<AudioRegion> { r }, move (4.0, 8.0, 0.0), [] (const AudioRegion& a, const Piece& p) { return getPart (a, p, spb); });
        check (after.size() == 2 && after[0].takes.size() == 2, "both halves keep their takes");
        after[0].chooseTake (1);
        check (after[0].clipOffset == (juce::int64) (12 * spb), "and the other take is still lined up");
    }

    std::cout << "Notes:\n";
    {
        const std::vector<MidiRegion> song { makeNotes (0.0, 16.0, { 0, 1, 2, 3, 4, 5, 8, 9, 12, 13 }) };
        check (near (played (rearrangeNotes (song, move (8.0, 12.0, 4.0))), { 0, 1, 2, 3, 4, 5, 8, 9, 12, 13 }), "moving keeps every note");
        check (near (played (rearrangeNotes (song, remove (4.0, 8.0))), { 0, 1, 2, 3, 4, 5, 8, 9 }), "deleting takes out just that part's notes");
        const auto copied = rearrangeNotes (song, copyTo (4.0, 8.0, 16.0));
        check (near (played (copied), { 0, 1, 2, 3, 4, 5, 8, 9, 12, 13, 16, 17 }) && idsAreDifferent (copied), "copying to the end adds them again");

        // Played by hand: the chorus's first kick is a hair before the beat.
        const std::vector<MidiRegion> loose { makeNotes (0.3, 15.7, { 1.0, 3.95, 5.0, 7.97, 9.0 }) };
        const auto hand = rearrangeNotes (loose, copyTo (4.0, 8.0, 16.0));
        check (near (played (hand), { 1.0, 3.95, 5.0, 7.97, 9.0, 16.0, 17.0 }), "a hair-early first note goes along with its part");

        auto quantized = loose;
        quantized[0].quantizeGrid = 0.5;
        check (near (played (rearrangeNotes (quantized, move (4.0, 8.0, 0.0))), { 0.0, 1.0, 5.0, 8.0, 9.0 }), "quantized parts too");

        // The next region starts a moment before the part ends (as in a real song): no empty sliver of it.
        const std::vector<MidiRegion> two { makeNotes (0.0, 7.9, { 0, 4 }), makeNotes (7.9, 8.0, { 8, 9 }) };
        check (rearrangeNotes (two, copyTo (4.0, 8.0, 16.0)).size() == 3 && near (played (rearrangeNotes (two, copyTo (4.0, 8.0, 16.0))), { 0, 4, 8, 9, 16 }),
               "no empty sliver of the region after it");

        // Beats that aren't exact numbers: nothing gets lost or doubled to rounding.
        bool allThere = true;
        for (int i = 1; i < 200; ++i)
        {
            const double start = i * 0.1, cut = std::floor (start) + 4.0;
            const std::vector<MidiRegion> odd { makeNotes (start, 12.0, { cut - 1.0, cut, cut + 1.0 }) };
            allThere = allThere && played (rearrangeNotes (odd, copyTo (cut, cut + 4.0, cut + 40.0))).size() == 5
                                && played (rearrangeNotes (odd, remove (cut, cut + 4.0))).size() == 1;
        }
        check (allThere, "a note right on the cut is never lost or doubled");
    }

    std::cout << "The volume line:\n";
    {
        const AutomationPoints curve { { 2.0, 1.0f }, { 6.0, 0.2f }, { 10.0, 0.8f }, { 10.0, 0.4f }, { 14.0, 0.6f } };
        const auto sameAs = [&] (const Pieces& pieces)
        {
            const auto after = rearrange (curve, pieces);
            double at = 0.0;
            for (const auto& p : pieces)
            {
                for (double b = p.from + 0.05; b < juce::jmin (p.to, 24.0); b += 0.1)
                    if (std::abs (AutomationCurve::valueAt (after, b + at - p.from) - AutomationCurve::valueAt (curve, b)) > 1.0e-3f)
                        return false;
                at += p.to - p.from;
            }
            return true;
        };
        check (sameAs (move (8.0, 12.0, 0.0)) && sameAs (move (4.0, 8.0, 16.0)), "moving a part keeps its levels");
        check (sameAs (copyTo (4.0, 12.0, 12.0)) && sameAs (copyTo (4.0, 12.0, 20.0)), "copying does too");
        check (sameAs (remove (4.0, 10.0)), "and deleting");
        check (rearrange (AutomationPoints {}, move (8.0, 12.0, 0.0)).empty(), "no line stays no line");
        check (rearrange (AutomationPoints { { 0.0, 0.7f } }, move (8.0, 12.0, 4.0)).size() == 1, "a steady level gets no extra points");
    }

    std::cout << "The section list:\n";
    {
        const List song { make ("Intro", 0, 8), make ("Verse 1", 8, 32), make ("Chorus", 40, 32) };
        auto names = [] (const List& list) { juce::StringArray n; for (const auto& s : list) n.add (s.name + "@" + juce::String (s.start)); return n.joinIntoString (" "); };
        check (names (rearrange (song, move (40, 72, 8))) == "Intro@0 Chorus@8 Verse 1@40", "moving the chorus before the verse");
        const auto copy = rearrange (song, copyTo (8, 40, 72));
        check (names (copy) == "Intro@0 Verse 1@8 Chorus@40 Verse 2@72" && copy[1].id != copy[3].id, "a copied verse gets the next number");
        check (names (rearrange (song, copyTo (40, 72, 72))) == "Intro@0 Verse 1@8 Chorus@40 Chorus@72", "a copied chorus is still the Chorus");
        check (names (rearrange (song, remove (8, 40))) == "Intro@0 Chorus@8", "deleting the verse");
        check (makeName ("Verse", {}) == "Verse 1" && makeName ("Bridge", song) == "Bridge", "names for new sections");

        // Recorded a little past the last part (ends at 72), or with a whole extra bar of music.
        check (getSongEnd (song, 74.5, 4.0) == 72.0 && getSongEnd (song, 76.0, 4.0) == 76.0 && getSongEnd (song, 50.0, 4.0) == 72.0, "where the song ends");
        check (trimShortTail (copyTo (8, 40, 72), song, 74.5, 4.0).size() == 2 && trimShortTail (copyTo (8, 40, 76), song, 76.0, 4.0).size() == 3
                 && trimShortTail (move (0, 8, 40), song, 74.5, 4.0).back().to == endless, "a short tail is only trimmed when something goes before it");

        auto list = song;
        setEnd (list, 0, 16.0, 4.0);
        check (list[0].length == 16.0 && list[1].start == 16.0 && list[1].getEnd() == 40.0, "dragging a shared edge moves both sections");
        setEnd (list, 0, 400.0, 4.0);
        check (list[0].getEnd() == 36.0 && list[1].length == 4.0, "but never past the next one");
        setEnd (list, 0, -5.0, 4.0);
        check (list[0].length == 4.0, "and never shorter than the shortest allowed");
        setEnd (list, 2, 100.0, 4.0);
        check (list[2].getEnd() == 100.0, "the last one can be as long as you like");
        list = { make ("A", 8, 8), make ("B", 32, 8) };
        setStart (list, 1, 2.0, 4.0);
        check (list[1].start == 16.0 && list[1].getEnd() == 40.0, "a left edge stops at the section before");
        setEnd (list, 0, 30.0, 4.0);
        check (list[0].getEnd() == 16.0 + 14.0 || list[1].start >= list[0].getEnd(), "sections never overlap");

        const auto& chorus = song[2];
        check (getDropTarget (song, chorus, 10.0, 10.0, 72.0) == 8.0 && getDropTarget (song, chorus, 38.0, 38.0, 72.0) == std::nullopt, "drop on the first half: before it");
        check (getDropTarget (song, song[0], 60.0, 60.0, 72.0) == 72.0 && getDropTarget (song, song[0], 900.0, 900.0, 72.0) == 72.0, "drop at the end, never past it");

        // Parts that don't start on a bar line: the singing comes back halfway through bar 20.
        check (snapToGrid (77.9, 78.0, 4.0, 0.3) == 78.0 && snapToGrid (76.25, 76.5, 4.0, 0.3) == 76.0 && snapToGrid (-1.0, -1.0, 4.0, 0.3) == 0.0,
               "edges go to beats, and a little easier to bar lines");
        List half { make ("Chorus", 40, 32), make ("Break", 72, 8), make ("Verse 2", 80, 32) };
        setEnd (half, 1, 78.0, 1.0);
        check (half[1].length == 6.0 && half[2].start == 78.0 && half[2].getEnd() == 112.0, "a break can end in the middle of a bar");
        setEnd (half, 1, 72.0, 1.0);
        check (half[1].length == 1.0, "a part can be as short as a beat");
        setEnd (half, 1, 78.0, 1.0);
        check (names (rearrange (half, move (72, 78, 40))) == "Break@40 Chorus@46 Verse 2@78", "and moves with its real length");
        check (getSongEnd ({ make ("A", 0, 78) }, 79.0, 4.0) == 78.0 && getDropTarget (half, half[1], 500.0, 500.0, 112.0) == 112.0, "the next part joins right on, not at the next bar");
        half.erase (half.begin() + 2);
        check (getStartForClick (half, 79.0, 4.0) == 78.0 && getStartForClick (half, 85.0, 4.0) == 84.0, "a new part starts right after the one before it");

        check (getRoomFrom (list, 0.0, 32.0) == 8.0 && getRoomFrom (list, 100.0, 32.0) == 32.0, "a new section only takes the room there is");
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
