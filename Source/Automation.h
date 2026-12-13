#pragma once
// Automation.h - a track's volume curve over time ("keyframes"): points that
// say "at this beat, play at this level", with smooth slides in between.
//
// The level is a share of the track's fader: 1 = as loud as the fader says,
// 0.5 = half that, 0 = silent. Before the first point the curve holds the first
// point's level; after the last point, the last one's. No points = no effect.

#include <juce_core/juce_core.h>
#include <atomic>
#include <vector>

struct AutomationPoint
{
    double beat = 0.0;
    float value = 1.0f; // 0 to 1
};

using AutomationPoints = std::vector<AutomationPoint>; // always sorted by beat

namespace AutomationCurve
{
    // The level at a beat (straight lines between points).
    inline float valueAt (const AutomationPoints& points, double beat)
    {
        if (points.empty())                return 1.0f;
        if (beat <= points.front().beat)   return points.front().value;
        if (beat >= points.back().beat)    return points.back().value;

        // The first point after `beat`, and the one before it.
        const auto next = std::upper_bound (points.begin(), points.end(), beat,
                                            [] (double b, const AutomationPoint& p) { return b < p.beat; });
        const auto& a = *(next - 1);
        const auto& b = *next;
        const double t = b.beat > a.beat ? (beat - a.beat) / (b.beat - a.beat) : 1.0;
        return (float) (a.value + (b.value - a.value) * t);
    }

    inline void sort (AutomationPoints& points)
    {
        std::stable_sort (points.begin(), points.end(), [] (const AutomationPoint& a, const AutomationPoint& b) { return a.beat < b.beat; });
    }
}

// One track's volume curve, safe to read from the audio thread while you edit it.
class TrackAutomation
{
public:
    // --- UI thread ---
    void setPoints (AutomationPoints newPoints)
    {
        AutomationCurve::sort (newPoints);
        hasPoints = ! newPoints.empty();
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        points.swap (newPoints); // (the old list is freed here, outside the audio thread)
    }

    AutomationPoints getPoints() const
    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        return points;
    }

    // --- Audio thread ---
    bool isActive() const { return hasPoints.load(); }

    float valueAt (double beat) const
    {
        const juce::SpinLock::ScopedTryLockType tryLock (lock);
        if (tryLock.isLocked())
            lastValue = AutomationCurve::valueAt (points, beat);
        return lastValue; // (if you're mid-edit this instant, keep the last level)
    }

private:
    mutable juce::SpinLock lock;
    AutomationPoints points;
    std::atomic<bool> hasPoints { false };
    mutable std::atomic<float> lastValue { 1.0f };
};
