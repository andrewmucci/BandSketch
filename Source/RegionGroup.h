#pragma once
// RegionGroup.h - moving several regions at once (Ctrl+A or Shift+click, then drag).
// Just the sums, with no screen or mouse in here, so Tools/TakesCheck.cpp can check them.

#include "AudioTrack.h"
#include "MidiTrack.h"
#include "Automation.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <vector>

namespace RegionGroup
{
    using Ids = std::set<int>; // region IDs (audio and instrument regions never share one)

    constexpr double tiny = 1.0e-6; // beats

    // How far the group really moves for a drag of `dragBeats`. It moves by whole grid
    // steps (grid 0 = no snapping), so everything keeps its own timing, and its first
    // region can't go before bar 1.
    inline double getShift (double dragBeats, double earliestStart, double grid)
    {
        if (grid <= 0.0)
            return juce::jmax (dragBeats, -earliestStart);

        return juce::jmax (std::round (dragBeats / grid), -std::floor (earliestStart / grid + tiny)) * grid;
    }

    template <typename Region>
    std::vector<Region> slide (std::vector<Region> regions, const Ids& ids, double shift)
    {
        for (auto& region : regions)
            if (ids.count (region.id) > 0)
                region.startBeat = juce::jmax (0.0, region.startBeat + shift);
        return regions;
    }

    // After the drop: the moved regions win over the ones they landed on (which are
    // trimmed or split around them), but never cut into each other.
    // placeOnTop (regions, region) is the track's own way of doing that for one region.
    template <typename Region, typename PlaceOnTop>
    std::vector<Region> settle (const std::vector<Region>& regions, const Ids& ids, PlaceOnTop&& placeOnTop)
    {
        std::vector<Region> moved, others;
        for (const auto& region : regions)
            (ids.count (region.id) > 0 ? moved : others).push_back (region);

        if (moved.empty() || others.empty())
            return regions;

        for (const auto& region : moved)
        {
            others = placeOnTop (others, region);
            std::erase_if (others, [&] (const Region& r) { return r.id == region.id; });
        }
        others.insert (others.end(), moved.begin(), moved.end());
        return others;
    }

    // Where a region was before the move, and whether it's one of the moved ones.
    struct Span { double start = 0.0, end = 0.0; bool moves = false; };

    // The track's volume curve, moved along. Each point belongs to the region it's in
    // (after a region: still that one; before them all: the first one).
    inline AutomationPoints slideAutomation (const AutomationPoints& points, std::vector<Span> spans, double shift)
    {
        if (points.empty() || shift == 0.0 || std::none_of (spans.begin(), spans.end(), [] (const Span& s) { return s.moves; }))
            return points;

        std::stable_sort (spans.begin(), spans.end(), [] (const Span& a, const Span& b) { return a.start < b.start; });

        AutomationPoints result;
        bool someFellOffTheStart = false;

        for (const auto& point : points)
        {
            const Span* owner = &spans.front();
            for (const auto& span : spans)
                if (span.start <= point.beat + tiny)
                    owner = &span;

            if (owner->moves)
            {
                if (point.beat + shift >= 0.0)
                    result.push_back ({ point.beat + shift, point.value });
                else
                    someFellOffTheStart = true;
            }
            else if (std::none_of (spans.begin(), spans.end(), [&] (const Span& s)
                     { return s.moves && point.beat >= s.start + shift - tiny && point.beat < s.end + shift - tiny; }))
            {
                result.push_back (point); // (unless a moved region landed on it)
            }
        }

        if (someFellOffTheStart) // keep the level the song now starts at
            result.insert (result.begin(), { 0.0, AutomationCurve::valueAt (points, -shift) });

        AutomationCurve::sort (result);
        return result;
    }

    // Cuts a region in two at `beat`: `region` becomes the left piece, and the right one
    // (a NEW region, playing the same audio or notes) is returned. Nothing if the cut
    // isn't inside the region.
    inline std::optional<AudioRegion> cut (AudioRegion& region, double beat, double samplesPerBeat)
    {
        const auto position = (juce::int64) std::llround ((beat - region.startBeat) * samplesPerBeat);
        if (position <= 0 || position >= region.length)
            return std::nullopt;

        AudioRegion right = region;
        right.id = AudioRegion::makeNewId();
        right.startBeat = region.startBeat + (double) position / samplesPerBeat;
        right.clipOffset = region.clipOffset + position;
        right.length = region.length - position;
        right.fadeIn = 0;   // (the fade-out stays at the very end, on this piece)
        region.length = position;
        region.fadeOut = 0; // (and the fade-in at the very start)
        return right;
    }

    inline std::optional<MidiRegion> cut (MidiRegion& region, double beat)
    {
        const double position = beat - region.startBeat;
        if (position <= tiny || position >= region.length - tiny)
            return std::nullopt;

        MidiRegion right = region;
        right.id = AudioRegion::makeNewId();
        right.startBeat = beat;
        right.contentOffset = region.contentOffset + position;
        right.length = region.length - position;
        region.length = position;
        return right;
    }
}
