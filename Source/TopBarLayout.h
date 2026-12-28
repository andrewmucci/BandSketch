#pragma once
// TopBarLayout.h - how wide the things in the middle of the top bar are. With plenty of
// room they're full size. In a small window they all shrink a little, so nothing sits on
// top of the gear or runs off the edge.

#include <algorithm>
#include <cmath>

struct TopBarLayout
{
    int button = 46, gap = 6;       // to start, play, record, cycle
    int beforeDisplay = 14, display = 420, afterDisplay = 8;
    int countIn = 88, beforeTuner = 8, tuner = 76;
    bool showTuner = true;          // (the T key opens it too)

    int total() const
    {
        return 4 * button + 3 * gap + beforeDisplay + display + afterDisplay + countIn + (showTuner ? beforeTuner + tuner : 0);
    }

    static TopBarLayout forWidth (int available)
    {
        const TopBarLayout full;
        const TopBarLayout small { 42, 4, 10, 340, 6, 84, 6, 70, true };

        // 1 = full size, 0 = as small as they go. (Rounded down, so the total never comes out too wide.)
        const double size = std::clamp ((double) (available - small.total()) / (full.total() - small.total()), 0.0, 1.0);
        const auto between = [size] (int smallest, int largest) { return smallest + (int) std::floor ((largest - smallest) * size); };

        TopBarLayout layout { between (small.button, full.button), between (small.gap, full.gap),
                              between (small.beforeDisplay, full.beforeDisplay), between (small.display, full.display),
                              between (small.afterDisplay, full.afterDisplay), between (small.countIn, full.countIn),
                              between (small.beforeTuner, full.beforeTuner), between (small.tuner, full.tuner), true };
        layout.showTuner = layout.total() <= available; // (only on a tiny screen, or with the interface size turned way up)
        return layout;
    }
};
