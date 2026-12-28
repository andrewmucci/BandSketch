#pragma once
// SoundWatch.h - notices when the sound device stops working while it still looks open.
// (Another program can take it over, for example.) Without this, Record would look like
// it's working while nothing is recorded.
//
// A working device asks for the next bit of sound about 100 times a second, and we count
// those. If the count stands still, the sound has stopped. MainComponent::watchTheSound()
// asks this what to do, 30 times a second.

#include <cstdint>

class SoundWatch
{
public:
    enum class Action
    {
        nothing,
        stopped, // the sound just stopped: tell them, and open the device again
        tryAgain, // still nothing: time for another go
        back      // it's working again
    };

    static constexpr int64_t patience = 2000;  // ms without sound before we call it stopped
    static constexpr int64_t retryEvery = 3000;

    // now: in ms. blocks: how many times the device has asked for sound. deviceOpen: is there one?
    Action update (int64_t now, uint32_t blocks, bool deviceOpen)
    {
        const bool moving = blocks != lastBlocks;
        lastBlocks = blocks;

        if (lost)
        {
            if (deviceOpen && moving)
            {
                lost = false;
                lastAlive = now;
                return Action::back;
            }
            if (now < nextTry)
                return Action::nothing;
            nextTry = now + retryEvery;
            return Action::tryAgain;
        }

        // (No device at all isn't our business: the status bar already says so.)
        if (moving || ! deviceOpen || lastAlive == 0)
            lastAlive = now > lastAlive ? now : lastAlive;

        if (now - lastAlive < patience)
            return Action::nothing;

        lost = true;
        nextTry = now + retryEvery;
        return Action::stopped;
    }

    // Don't judge until then: the devices are being changed on purpose, or the computer just woke up.
    void leaveAloneUntil (int64_t time) { lost = false; lastAlive = time; }

    bool isLost() const { return lost; }

private:
    bool lost = false;
    uint32_t lastBlocks = 0;
    int64_t lastAlive = 0, nextTry = 0;
};
