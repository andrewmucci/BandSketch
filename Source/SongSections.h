#pragma once
// SongSections.h - the named parts of a song (Intro, Verse 1, Chorus...), and moving,
// copying or deleting a whole part on every track at once.
// Just the sums, with no screen or mouse in here, so Tools/SectionsCheck.cpp can check them.
//
// Every edit works the same way: the new song is a list of PIECES of the old one, played
// one after another. Moving the chorus in front of the verse, for example, is
//   [start of song - verse] [chorus] [verse] [after the chorus - end]
// Each track's regions, notes and volume curve are cut and glued together in that order.

#include "RegionGroup.h"

struct SongSection
{
    int id = AudioRegion::makeNewId();
    juce::String name;
    double start = 0.0, length = 0.0; // in beats

    double getEnd() const { return start + length; }
};

namespace SongSections
{
    using List = std::vector<SongSection>; // sorted, and never overlapping (gaps are fine)
    using RegionGroup::tiny;

    struct Piece { double from = 0.0, to = 0.0; }; // a stretch of the old song
    using Pieces = std::vector<Piece>;
    constexpr double endless = 1.0e9; // "to the end of the song, however long it is"

    //==========================================================================
    // The edits, as pieces

    inline Pieces tidy (Pieces pieces) // leaves out empty pieces, and joins ones that carry straight on
    {
        Pieces result;
        for (const auto& p : pieces)
        {
            if (p.to <= p.from + tiny)
                continue;
            if (! result.empty() && std::abs (result.back().to - p.from) < tiny)
                result.back().to = p.to;
            else
                result.push_back (p);
        }
        return result;
    }

    // Moves [start, end) so it begins where `target` is now. (A target inside it = no move.)
    inline Pieces move (double start, double end, double target)
    {
        if (target < start)
            return tidy ({ { 0.0, target }, { start, end }, { target, start }, { end, endless } });
        if (target > end)
            return tidy ({ { 0.0, start }, { end, target }, { start, end }, { target, endless } });
        return { { 0.0, endless } };
    }

    // Puts a copy of [start, end) in at `target`; everything after that moves later.
    inline Pieces copyTo (double start, double end, double target)
    {
        // (Not tidied: the copy may carry straight on from `target` in the old song, but it's still a copy.)
        Pieces pieces;
        for (const Piece p : { Piece { 0.0, target }, Piece { start, end }, Piece { target, endless } })
            if (p.to > p.from + tiny)
                pieces.push_back (p);
        return pieces;
    }

    // Takes [start, end) out; everything after it moves earlier.
    inline Pieces remove (double start, double end) { return tidy ({ { 0.0, start }, { end, endless } }); }

    //==========================================================================
    // Cutting and gluing a track

    constexpr double fadeSeconds = 0.003; // where a recording is cut: too short to hear, but stops a click

    // The part of a region inside a piece, still at its old place (or nothing).
    inline std::optional<AudioRegion> getPart (AudioRegion region, const Piece& piece, double samplesPerBeat)
    {
        const auto fade = (juce::int64) (fadeSeconds * region.clip->sampleRate);
        const auto toSamples = [&] (double beat) { return (juce::int64) std::llround ((beat - region.startBeat) * samplesPerBeat); };

        // How much of the region is in this piece? (A sliver left over from rounding isn't worth a box.)
        const auto first = juce::jmax ((juce::int64) 0, toSamples (piece.from));
        const auto last = piece.to < endless ? juce::jmin (region.length, toSamples (piece.to)) : region.length;
        const auto sliver = (juce::int64) (0.01 * region.clip->sampleRate);
        if (last <= first || (last - first < sliver && last - first < region.length))
            return {};
        if (const auto right = RegionGroup::cut (region, piece.from, samplesPerBeat))
        {
            region = *right;
            region.fadeIn = fade;
        }
        if (piece.to < endless && RegionGroup::cut (region, piece.to, samplesPerBeat))
            region.fadeOut = fade;
        return region;
    }

    // A key played a hair before the first beat of a part was meant for that part: it goes
    // along with it, onto its first beat (or the chorus would lose its first kick).
    constexpr double aHairEarly = 0.1; // beats

    inline std::optional<MidiRegion> getPart (const MidiRegion& whole, const Piece& piece)
    {
        constexpr double sliver = 0.01;
        const double overlap = juce::jmin (piece.to, whole.getEndBeat()) - juce::jmax (piece.from, whole.startBeat);
        if (overlap <= tiny || (overlap < sliver && overlap < whole.length - tiny))
            return {};

        const auto isEarlyFor = [&whole] (const MidiNote& note, double beat)
        {
            const double raw = whole.startBeat + note.startBeat - whole.contentOffset;
            return ! note.isPedal() && note.startBeat >= whole.contentOffset - tiny
                    && raw < beat + tiny && whole.getNoteStart (note) >= beat - aHairEarly;
        };

        auto region = whole;
        const auto right = RegionGroup::cut (region, piece.from);
        if (right)
            region = *right;
        const bool cutsEnd = piece.to < endless && RegionGroup::cut (region, piece.to).has_value();

        if (whole.notes != nullptr)
        {
            MidiNotes notes;
            bool changed = false;
            for (auto note : *whole.notes)
            {
                if (cutsEnd && isEarlyFor (note, piece.to) && note.startBeat < region.contentOffset + region.length)
                {
                    changed = true; // (it belongs to the next part)
                    continue;
                }
                if (right && isEarlyFor (note, piece.from) && note.startBeat != region.contentOffset)
                {
                    const double shift = region.contentOffset - note.startBeat;
                    note.startBeat += shift;
                    note.lengthInBeats = juce::jmax (0.05, note.lengthInBeats - shift);
                    changed = true;
                }
                notes.push_back (note);
            }
            if (changed)
            {
                std::stable_sort (notes.begin(), notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });
                region.notes = std::make_shared<const MidiNotes> (std::move (notes));
            }
        }

        // A sliver of a region that starts just before the next part, with nothing to play in it? Leave it out.
        if (region.length < 0.5 && region.length < whole.length - tiny)
        {
            const auto& notes = region.notes;
            if (notes == nullptr || std::none_of (notes->begin(), notes->end(), [&region] (const MidiNote& note)
                { return ! note.isPedal() && note.startBeat >= region.contentOffset && region.getNoteStart (note) < region.getEndBeat(); }))
                return {};
        }
        return region;
    }

    // One track's regions, in the new order. partOf (region, piece) is getPart for its kind.
    template <typename Region, typename PartOf>
    std::vector<Region> rearrange (const std::vector<Region>& regions, const Pieces& pieces, PartOf&& partOf)
    {
        std::vector<Region> result;
        RegionGroup::Ids used;
        double at = 0.0; // where this piece starts in the new song
        for (const auto& piece : pieces)
        {
            for (const auto& region : regions)
                if (std::optional<Region> part = partOf (region, piece))
                {
                    part->startBeat = juce::jmax (0.0, part->startBeat + at - piece.from);
                    part->id = used.insert (region.id).second ? region.id : AudioRegion::makeNewId(); // (every region has its own ID)
                    result.push_back (std::move (*part));
                }
            at += piece.to - piece.from;
        }
        std::stable_sort (result.begin(), result.end(), [] (const Region& a, const Region& b) { return a.startBeat < b.startBeat; });
        return result;
    }

    // The track's volume curve, in the new order. Every piece keeps exactly the levels it
    // had, so a point is added on each side of a join (unless the level was steady there).
    inline AutomationPoints rearrange (const AutomationPoints& points, const Pieces& pieces)
    {
        if (points.empty())
            return points;

        const auto levelJustBefore = [&points] (double beat)
        {
            for (size_t i = 0; i < points.size(); ++i) // (a jump = two points at the same beat: the first one counts)
                if (std::abs (points[i].beat - beat) < tiny)
                    return points[i].value;
            return AutomationCurve::valueAt (points, beat);
        };

        struct Point { AutomationPoint point; bool added; };
        std::vector<Point> all;
        double at = 0.0;
        for (const auto& piece : pieces)
        {
            const double shift = at - piece.from;
            float level = AutomationCurve::valueAt (points, piece.from + tiny * 0.5);
            for (const auto& p : points)
                if (std::abs (p.beat - piece.from) < tiny)
                    level = p.value; // (the last one there)
            const bool isRealPoint = std::any_of (points.begin(), points.end(), [&] (const AutomationPoint& p) { return std::abs (p.beat - piece.from) < tiny; });
            all.push_back ({ { at, level }, ! isRealPoint });
            for (const auto& p : points)
                if (p.beat > piece.from + tiny && p.beat < piece.to - tiny)
                    all.push_back ({ { p.beat + shift, p.value }, false });
            if (piece.to < endless)
                all.push_back ({ { piece.to + shift, levelJustBefore (piece.to) }, true });
            at += piece.to - piece.from;
        }

        // Leave out the added points that make no difference.
        AutomationPoints result;
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto same = [&] (float other) { return std::abs (other - all[i].point.value) < 1.0e-5f; };
            const bool sameBefore = result.empty() || same (result.back().value);
            const bool sameAfter = i + 1 >= all.size() || same (all[i + 1].point.value);
            const bool isOnlyOne = result.empty() && i + 1 >= all.size();
            if (! all[i].added || ! sameBefore || ! sameAfter || isOnlyOne)
                result.push_back (all[i].point);
        }
        return result;
    }

    //==========================================================================
    // Names

    // "Verse 2" -> "Verse" and 2. No number = 0.
    inline std::pair<juce::String, int> splitName (const juce::String& name)
    {
        const auto number = name.fromLastOccurrenceOf (" ", false, false);
        if (number.isNotEmpty() && number.containsOnly ("0123456789") && number.length() < 4 && name.containsChar (' '))
            return { name.upToLastOccurrenceOf (" ", false, false).trim(), number.getIntValue() };
        return { name, 0 };
    }

    // Verses are numbered, because each has its own words. Everything else keeps its name.
    inline juce::String makeName (const juce::String& wanted, const List& sections)
    {
        const auto [base, number] = splitName (wanted);
        if (number == 0 && ! base.equalsIgnoreCase ("Verse"))
            return wanted;
        int highest = 0;
        for (const auto& s : sections)
            if (const auto [otherBase, otherNumber] = splitName (s.name); otherBase.equalsIgnoreCase (base))
                highest = juce::jmax (highest, otherNumber, 1);
        return base + " " + juce::String (highest + 1);
    }

    //==========================================================================
    // The list of sections

    inline void sort (List& sections)
    {
        std::stable_sort (sections.begin(), sections.end(), [] (const SongSection& a, const SongSection& b) { return a.start < b.start; });
    }

    // The sections, in the new order (copies get their own ID, and verses the next number).
    inline List rearrange (const List& sections, const Pieces& pieces)
    {
        List result;
        RegionGroup::Ids used;
        double at = 0.0;
        for (const auto& piece : pieces)
        {
            for (auto section : sections)
            {
                const double start = juce::jmax (section.start, piece.from), end = juce::jmin (section.getEnd(), piece.to);
                if (end <= start + tiny)
                    continue;
                section.start = start + at - piece.from;
                section.length = end - start;
                if (! used.insert (section.id).second)
                {
                    section.id = AudioRegion::makeNewId();
                    section.name = makeName (section.name, sections);
                }
                result.push_back (std::move (section));
            }
            at += piece.to - piece.from;
        }
        sort (result);
        return result;
    }

    inline const SongSection* find (const List& sections, int id)
    {
        for (const auto& s : sections)
            if (s.id == id)
                return &s;
        return nullptr;
    }

    inline const SongSection* findAt (const List& sections, double beat)
    {
        for (const auto& s : sections)
            if (beat >= s.start && beat < s.getEnd())
                return &s;
        return nullptr;
    }

    inline double getEnd (const List& sections) { return sections.empty() ? 0.0 : sections.back().getEnd(); }

    inline double roundUpToBar (double beat, double beatsPerBar) { return std::ceil (beat / beatsPerBar - 1.0e-4) * beatsPerBar; }

    // Where the song ends, for putting a part after everything else. A recording usually
    // runs on a little after the last part (you stop it a moment late): that doesn't count.
    inline bool hasShortTail (const List& sections, double musicEnd, double beatsPerBar)
    {
        return ! sections.empty() && musicEnd < getEnd (sections) + beatsPerBar - tiny;
    }

    inline double getSongEnd (const List& sections, double musicEnd, double beatsPerBar)
    {
        return hasShortTail (sections, musicEnd, beatsPerBar) ? getEnd (sections)
                                                             : roundUpToBar (juce::jmax (musicEnd, getEnd (sections)), beatsPerBar);
    }

    // ...and that little bit is trimmed off if an edit would put it after some other part.
    // (Only trimmed: drag the region's right edge to bring it back.)
    inline Pieces trimShortTail (Pieces pieces, const List& sections, double musicEnd, double beatsPerBar)
    {
        if (pieces.size() > 1 && hasShortTail (sections, musicEnd, beatsPerBar)
             && pieces.back().to >= endless && std::abs (pieces.back().from - getEnd (sections)) < tiny)
            pieces.pop_back();
        return pieces;
    }

    // Room for a new section from `start`: as long as it wants to be, but never over the next one.
    inline double getRoomFrom (const List& sections, double start, double wanted)
    {
        for (const auto& s : sections)
            if (s.getEnd() > start + tiny)
                wanted = juce::jmin (wanted, s.start - start);
        return juce::jmax (0.0, wanted);
    }

    // Dragging a section's right edge. If the next one starts right there, its start moves too.
    inline void setEnd (List& sections, size_t index, double end, double shortest)
    {
        auto& s = sections[index];
        const bool hasNext = index + 1 < sections.size();
        const bool touching = hasNext && std::abs (sections[index + 1].start - s.getEnd()) < tiny;
        double latest = endless;
        if (hasNext)
            latest = touching ? sections[index + 1].getEnd() - juce::jmin (shortest, sections[index + 1].length) : sections[index + 1].start;
        end = juce::jmax (s.start + juce::jmin (shortest, s.length), juce::jmin (end, juce::jmax (latest, s.getEnd() * (touching ? 1.0 : 0.0))));
        if (touching)
        {
            sections[index + 1].length += sections[index + 1].start - end;
            sections[index + 1].start = end;
        }
        s.length = end - s.start;
    }

    // ...and its left edge (up to the end of the one before it).
    inline void setStart (List& sections, size_t index, double start, double shortest)
    {
        auto& s = sections[index];
        const double earliest = index > 0 ? sections[index - 1].getEnd() : 0.0, end = s.getEnd();
        start = juce::jmin (juce::jmax (start, earliest), end - juce::jmin (shortest, s.length));
        s.start = start;
        s.length = end - start;
    }

    // A part doesn't have to start on a bar line: singers come in halfway through a bar, or
    // there's a two-beat break. So edges go to the beat lines you can see (finer as you zoom
    // in), like regions do, but a bar line pulls a little harder than the rest.
    inline double snapToGrid (double beat, double snappedToBeatLine, double beatsPerBar, double pull)
    {
        const double bar = std::round (beat / beatsPerBar) * beatsPerBar;
        return juce::jmax (0.0, std::abs (beat - bar) <= pull ? bar : snappedToBeatLine);
    }

    // A click on an empty spot: a new part there starts at the bar line before the click, or
    // right after the part before it, if that ends later.
    inline double getStartForClick (const List& sections, double beat, double beatsPerBar)
    {
        double start = std::floor (juce::jmax (0.0, beat) / beatsPerBar + 1.0e-6) * beatsPerBar;
        for (const auto& s : sections)
            if (s.getEnd() <= beat + tiny)
                start = juce::jmax (start, s.getEnd());
        return start;
    }

    // Dragging a section to `beat` (and the same place, snapped): where it would go in. Never
    // into the middle of another section. Nothing = it would stay where it is.
    inline std::optional<double> getDropTarget (const List& sections, const SongSection& moving, double beat,
                                                double snappedBeat, double songEnd)
    {
        double target = juce::jlimit (0.0, juce::jmax (0.0, songEnd), snappedBeat);
        if (const auto* over = findAt (sections, beat); over != nullptr)
            target = beat < over->start + over->length / 2 ? over->start : over->getEnd();
        else if (const auto* on = findAt (sections, target); on != nullptr && target > on->start + tiny)
            target = target < on->start + on->length / 2 ? on->start : on->getEnd();

        if (target >= moving.start - tiny && target <= moving.getEnd() + tiny)
            return {};
        return target;
    }
}
