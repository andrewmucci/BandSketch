#include "SongFile.h"
#include <map>

// The file looks like this (you can open it in Notepad):
//
// <BandSketchSong version="1" bpm="120" timeSigNumerator="4" timeSigDenominator="4" pianoVolume="0.8">
//   <AudioTrack name="Audio 1" volume="1">
//     <Region name="Take 1" file="Audio/Take 1.wav" startBeat="4" clipOffset="0" length="96000"/>
//   </AudioTrack>
// </BandSketchSong>

namespace
{
    constexpr int currentVersion = 1; // bump this if the format changes, so newer versions can read old songs

    juce::File getAudioFolder (const juce::File& songFile)
    {
        return songFile.getParentDirectory().getChildFile ("Audio");
    }

    // Makes sure a clip's WAV lives inside this song's Audio folder, and returns
    // its path relative to the song folder, e.g. "Audio/Take 1.wav".
    juce::String storeClipInSong (const AudioClip& clip, const juce::File& songFile, const juce::String& nameHint)
    {
        const auto songFolder = songFile.getParentDirectory();
        const auto audioFolder = getAudioFolder (songFile);

        if (! clip.file.isAChildOf (audioFolder) || ! clip.file.existsAsFile())
        {
            audioFolder.createDirectory();

            if (clip.file.existsAsFile())
            {
                // It's somewhere else (the Recordings folder, or another song): copy it in.
                const auto copy = audioFolder.getNonexistentChildFile (clip.file.getFileNameWithoutExtension(), ".wav");
                if (clip.file.copyFileTo (copy))
                    clip.file = copy;
            }
            else
            {
                // There's no file at all (it was never saved, or was deleted): write it from memory.
                clip.saveToWavFile (audioFolder, nameHint);
            }
        }

        // "Audio\Take 1.wav" -> "Audio/Take 1.wav" (forward slashes work everywhere)
        return clip.file.getRelativePathFrom (songFolder).replaceCharacter ('\\', '/');
    }
}

juce::File SongFile::getDefaultSongsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("BandSketch")
               .getChildFile ("Songs");
}

juce::Result SongFile::save (const SongState& song, const juce::File& songFile)
{
    if (! songFile.getParentDirectory().createDirectory())
        return juce::Result::fail ("Couldn't create the folder " + songFile.getParentDirectory().getFullPathName());

    juce::XmlElement root ("BandSketchSong");
    root.setAttribute ("version", currentVersion);
    root.setAttribute ("bpm", song.bpm);
    root.setAttribute ("timeSigNumerator", song.timeSigNumerator);
    root.setAttribute ("timeSigDenominator", song.timeSigDenominator);
    root.setAttribute ("pianoVolume", song.pianoVolume);

    for (const auto& track : song.tracks)
    {
        auto* trackXml = root.createNewChildElement ("AudioTrack");
        trackXml->setAttribute ("name", track.name);
        trackXml->setAttribute ("volume", track.volume);

        for (const auto& region : track.regions)
        {
            auto* regionXml = trackXml->createNewChildElement ("Region");
            regionXml->setAttribute ("name", region.name);
            regionXml->setAttribute ("file", storeClipInSong (*region.clip, songFile, region.name));
            regionXml->setAttribute ("startBeat", region.startBeat);
            regionXml->setAttribute ("clipOffset", juce::String (region.clipOffset)); // as text: XML has no 64-bit numbers
            regionXml->setAttribute ("length", juce::String (region.length));
        }
    }

    if (! root.writeTo (songFile))
        return juce::Result::fail ("Couldn't write " + songFile.getFullPathName());

    return juce::Result::ok();
}

juce::Result SongFile::load (const juce::File& songFile, SongState& song, juce::StringArray& warnings)
{
    const auto root = juce::XmlDocument::parse (songFile);
    if (root == nullptr || ! root->hasTagName ("BandSketchSong"))
        return juce::Result::fail (songFile.getFileName() + " isn't a BandSketch song.");

    if (root->getIntAttribute ("version") > currentVersion)
        return juce::Result::fail (songFile.getFileName() + " was made by a newer version of BandSketch.");

    song = {};
    song.bpm = root->getDoubleAttribute ("bpm", 120.0);
    song.timeSigNumerator = root->getIntAttribute ("timeSigNumerator", 4);
    song.timeSigDenominator = root->getIntAttribute ("timeSigDenominator", 4);
    song.pianoVolume = (float) root->getDoubleAttribute ("pianoVolume", 0.8);

    // Several regions can play the same WAV (after a split). Load each file only
    // once, so they share one clip in memory, just like before saving.
    std::map<juce::String, std::shared_ptr<const AudioClip>> loadedClips;
    const auto songFolder = songFile.getParentDirectory();

    for (auto* trackXml : root->getChildWithTagNameIterator ("AudioTrack"))
    {
        if ((int) song.tracks.size() >= AudioTrackList::maxTracks)
            break;

        SongState::Track track;
        track.name = trackXml->getStringAttribute ("name", "Audio " + juce::String (song.tracks.size() + 1));
        track.volume = (float) trackXml->getDoubleAttribute ("volume", 1.0);

        for (auto* regionXml : trackXml->getChildWithTagNameIterator ("Region"))
        {
            const auto path = regionXml->getStringAttribute ("file");

            if (loadedClips.find (path) == loadedClips.end())
            {
                const auto wavFile = songFolder.getChildFile (path);
                loadedClips[path] = AudioClip::loadFromWavFile (wavFile);

                if (loadedClips[path] == nullptr)
                    warnings.add (path);
            }

            const auto clip = loadedClips[path];
            if (clip == nullptr)
                continue; // missing file: skip this region, but keep opening the rest

            AudioRegion region;
            region.name = regionXml->getStringAttribute ("name");
            region.clip = clip;
            region.startBeat = regionXml->getDoubleAttribute ("startBeat");
            region.clipOffset = regionXml->getStringAttribute ("clipOffset").getLargeIntValue();
            region.length = regionXml->getStringAttribute ("length").getLargeIntValue();

            // Guard against a hand-edited file pointing past the end of the audio.
            region.clipOffset = juce::jlimit ((juce::int64) 0, clip->getLength() - 1, region.clipOffset);
            region.length = juce::jlimit ((juce::int64) 1, clip->getLength() - region.clipOffset, region.length);

            track.regions.push_back (region);
        }

        song.tracks.push_back (std::move (track));
    }

    if (song.tracks.empty())
        song.tracks.push_back ({ "Audio 1", 1.0f, {} }); // always at least one audio track

    return juce::Result::ok();
}
