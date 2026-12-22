// SongFileCheck - a small developer tool (not part of the app): checks that songs
// with lots of tracks save and open again, and that a song with too many tracks
// is refused (opening and saving it would lose the extra ones).
//
//   SongFileCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/SongFile.h"
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const char* what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    SongState makeSong (int audioTracks, const std::shared_ptr<const AudioClip>& clip)
    {
        SongState song;
        song.instrumentTracks.resize (1);
        for (int i = 0; i < audioTracks; ++i)
        {
            SongState::Track track;
            track.name = "Track " + juce::String (i + 1);
            track.volume = 0.25f + 0.01f * (float) i;
            AudioRegion region;
            region.clip = clip;
            region.startBeat = i;
            region.length = clip->getLength();
            track.regions.push_back (region);
            if (i == 1)
                track.mixCheckOnPurpose = { "faderDown", "muted" };
            song.tracks.push_back (track);
            song.trackOrder.push_back (audioTracks - 1 - i); // upside down, to check the order is kept
        }
        song.trackOrder.push_back (-1);
        song.mixCheckOnPurpose = { "quietMix" };
        song.exportSilenceBefore = 5;
        for (int i = 0; i < 2; ++i)
        {
            SongSection section;
            section.name = i == 0 ? "Verse 1" : "Chorus & \"hook\"";
            section.start = i * 40.0;
            section.length = 32.0;
            song.sections.push_back (section);
        }
        song.instrumentTracks[0].mixCheckOnPurpose = { "muted" };
        return song;
    }
}

int main()
{
    // A recovery copy is written the same way as a song, but never moves or tidies away any audio.
    const auto folder = juce::File::createTempFile ("SongFileCheck");
    folder.createDirectory();
    juce::AudioBuffer<float> audio (1, 4800);
    audio.clear();
    const auto clip = std::make_shared<const AudioClip> (std::move (audio), 48000.0);

    const auto versionOf = [] (const juce::File& file) { return juce::XmlDocument::parse (file)->getIntAttribute ("version"); };

    std::cout << "A full song (" << AudioTrackList::maxTracks << " audio tracks):\n";
    {
        const auto song = makeSong (AudioTrackList::maxTracks, clip);
        const auto file = folder.getChildFile ("full.bandsketch");
        check (SongFile::saveRecoveryCopy (song, file).wasOk(), "saves");
        SongState back;
        juce::StringArray warnings;
        check (SongFile::load (file, back, warnings).wasOk() && warnings.isEmpty(), "opens again");
        bool same = back.tracks.size() == song.tracks.size() && back.trackOrder == song.trackOrder;
        for (size_t i = 0; same && i < song.tracks.size(); ++i)
            same = back.tracks[i].name == song.tracks[i].name
                    && std::abs (back.tracks[i].volume - song.tracks[i].volume) < 0.0001f
                    && back.tracks[i].regions.size() == 1
                    && std::abs (back.tracks[i].regions[0].startBeat - (double) i) < 0.0001;
        check (same, "every track, region and the order are the same");
        check (back.tracks[1].mixCheckOnPurpose == song.tracks[1].mixCheckOnPurpose && back.tracks[0].mixCheckOnPurpose.isEmpty()
                   && back.mixCheckOnPurpose == song.mixCheckOnPurpose
                   && back.instrumentTracks[0].mixCheckOnPurpose == song.instrumentTracks[0].mixCheckOnPurpose,
               "\"It's on purpose\" choices are remembered");
        check (back.exportSilenceBefore == 5, "the silence before exports is remembered");
        check (back.sections.size() == 2 && back.sections[0].name == "Verse 1" && back.sections[1].name == "Chorus & \"hook\""
                 && back.sections[1].start == 40.0 && back.sections[1].length == 32.0, "the song's sections are remembered");
        check (versionOf (file) == 3, "is marked so BandSketch 1.10 and older won't open it (and lose tracks)");
    }

    std::cout << "Songs older versions can open:\n";
    {
        const auto eight = folder.getChildFile ("eight.bandsketch"), nine = folder.getChildFile ("nine.bandsketch");
        SongFile::saveRecoveryCopy (makeSong (8, clip), eight);
        SongFile::saveRecoveryCopy (makeSong (9, clip), nine);
        check (versionOf (eight) == 2, "8 audio tracks: still opens in older versions");
        check (versionOf (nine) == 3, "9 audio tracks: needs this version");
    }

    std::cout << "Too many tracks:\n";
    {
        const auto file = folder.getChildFile ("toomany.bandsketch");
        SongFile::saveRecoveryCopy (makeSong (AudioTrackList::maxTracks + 1, clip), file);
        SongState back;
        juce::StringArray warnings;
        const auto result = SongFile::load (file, back, warnings);
        check (result.failed(), "isn't opened");
        std::cout << "        \"" << result.getErrorMessage() << "\"\n";
    }

    folder.deleteRecursively(); // (our own temporary folder)
    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
