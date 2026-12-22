#include "SongFile.h"
#include "LeadIn.h"
#include "KeyFinder.h"
#include "TrackColours.h"
#include <map>

// The file looks like this (you can open it in Notepad):
//
// <BandSketchSong version="2" bpm="120" timeSigNumerator="4" timeSigDenominator="4">
//   <AudioTrack name="Audio 1" volume="1">
//     <Region name="Take 1" file="Audio/Take 1.wav" startBeat="4" clipOffset="0" length="96000"/>
//   </AudioTrack>
//   <InstrumentTrack name="Piano" volume="0.8" instrument="LivingRoom Upright/Piano.sfz">
//     <Notes id="1">                                   <- a recording's notes (shared by its split pieces)
//       <Note key="60" velocity="90" start="0" length="0.5"/>    <- key 128 = the sustain pedal
//     </Notes>
//     <Region name="Take 2" notes="1" startBeat="8" contentOffset="0" length="16"/>
//   </InstrumentTrack>
// </BandSketchSong>
//
// (Version 1 songs had a single <PianoTrack>, with its settings on <BandSketchSong>.)

namespace
{
    // Smart Controls are saved as one line of numbers: "0.5 0.5 0 0 0.3 0.2"
    juce::String knobsToText (const TrackEffects::KnobValues& values)
    {
        juce::StringArray numbers;
        for (auto value : values)
            numbers.add (juce::String (value, 3));
        return numbers.joinIntoString (" ");
    }

    TrackEffects::KnobValues knobsFromText (const juce::String& text)
    {
        auto values = TrackEffects::getDefaults(); // (older songs have no Smart Controls)
        const auto numbers = juce::StringArray::fromTokens (text, " ", "");
        for (int i = 0; i < juce::jmin (numbers.size(), (int) values.size()); ++i)
            values[(size_t) i] = juce::jlimit (0.0f, 1.0f, numbers[i].getFloatValue());
        return values;
    }

    // 2 = several instrument tracks
    // 3 = more than 8 audio tracks. BandSketch 1.10 and older had room for 8 and would
    //     silently drop the rest, so these songs are marked 3, which they refuse to open.
    //     Smaller songs are still saved as 2, so older versions can open them.
    constexpr int currentVersion = 3;
    constexpr int mostAudioTracksInVersion2 = 8;

    int versionFor (const SongState& song) { return (int) song.tracks.size() > mostAudioTracksInVersion2 ? 3 : 2; }

    // An instrument track's regions. Split pieces share one list of notes, so we
    // write each list once with an ID number, and the regions point at it by number.
    void writeMidiRegions (juce::XmlElement& trackXml, const std::vector<MidiRegion>& regions)
    {
        std::map<const MidiNotes*, int> notesIds;

        for (const auto& region : regions)
        {
            auto [entry, isNew] = notesIds.try_emplace (region.notes.get(), (int) notesIds.size() + 1);

            if (isNew)
            {
                auto* notesXml = trackXml.createNewChildElement ("Notes");
                notesXml->setAttribute ("id", entry->second);

                for (const auto& note : *region.notes)
                {
                    auto* noteXml = notesXml->createNewChildElement ("Note");
                    noteXml->setAttribute ("key", note.noteNumber);
                    noteXml->setAttribute ("velocity", note.velocity);
                    noteXml->setAttribute ("start", note.startBeat);
                    noteXml->setAttribute ("length", note.lengthInBeats);
                }
            }

            auto* regionXml = trackXml.createNewChildElement ("Region");
            regionXml->setAttribute ("name", region.name);
            regionXml->setAttribute ("notes", entry->second);
            regionXml->setAttribute ("startBeat", region.startBeat);
            regionXml->setAttribute ("contentOffset", region.contentOffset);
            regionXml->setAttribute ("length", region.length);
            regionXml->setAttribute ("quantizeGrid", region.quantizeGrid);
            regionXml->setAttribute ("quantizeStrength", region.quantizeStrength);
            if (region.byDrummer)
                regionXml->setAttribute ("byDrummer", true);
            if (region.numTakes > 1)
            {
                regionXml->setAttribute ("numTakes", region.numTakes);
                regionXml->setAttribute ("currentTake", region.currentTake);
                regionXml->setAttribute ("takeSpacing", region.takeSpacing);
            }
        }
    }

    std::vector<MidiRegion> readMidiRegions (const juce::XmlElement& trackXml)
    {
        std::map<int, std::shared_ptr<const MidiNotes>> notesById;

        for (auto* notesXml : trackXml.getChildWithTagNameIterator ("Notes"))
        {
            MidiNotes notes;
            for (auto* noteXml : notesXml->getChildWithTagNameIterator ("Note"))
                notes.push_back ({ juce::jlimit (0, MidiNote::sustainPedal, noteXml->getIntAttribute ("key", 60)), // 128 = sustain pedal
                                   juce::jlimit (1, 127, noteXml->getIntAttribute ("velocity", 100)),
                                   juce::jmax (0.0, noteXml->getDoubleAttribute ("start")),
                                   juce::jmax (1.0 / 64.0, noteXml->getDoubleAttribute ("length", 0.25)) });

            std::stable_sort (notes.begin(), notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });
            notesById[notesXml->getIntAttribute ("id")] = std::make_shared<const MidiNotes> (std::move (notes));
        }

        std::vector<MidiRegion> regions;
        for (auto* regionXml : trackXml.getChildWithTagNameIterator ("Region"))
        {
            const auto found = notesById.find (regionXml->getIntAttribute ("notes"));
            if (found == notesById.end())
                continue;

            MidiRegion region;
            region.name = regionXml->getStringAttribute ("name");
            region.notes = found->second;
            region.startBeat = juce::jmax (0.0, regionXml->getDoubleAttribute ("startBeat"));
            region.contentOffset = juce::jmax (0.0, regionXml->getDoubleAttribute ("contentOffset"));
            region.length = juce::jmax (1.0 / 8.0, regionXml->getDoubleAttribute ("length", 4.0));
            region.quantizeGrid = juce::jmax (0.0, regionXml->getDoubleAttribute ("quantizeGrid", 0.0)); // (older songs: off)
            region.quantizeStrength = (float) juce::jlimit (0.0, 1.0, regionXml->getDoubleAttribute ("quantizeStrength", 1.0));
            region.takeSpacing = juce::jmax (0.0, regionXml->getDoubleAttribute ("takeSpacing"));
            region.numTakes = region.takeSpacing > 0.0 ? juce::jlimit (1, 999, regionXml->getIntAttribute ("numTakes", 1)) : 1;
            region.currentTake = juce::jlimit (0, region.numTakes - 1, regionXml->getIntAttribute ("currentTake"));
            region.byDrummer = regionXml->getBoolAttribute ("byDrummer");
            regions.push_back (region);
        }

        return regions;
    } // bump this if the format changes, so newer versions can read old songs

    juce::File getAudioFolder (const juce::File& songFile)
    {
        return songFile.getParentDirectory().getChildFile ("Audio");
    }

    // True while saveRecoveryCopy() is writing (UI thread only): see storeClipInSong.
    bool writingRecoveryCopy = false;

    // A clip's place, as written in a song: relative to the song folder ("Audio/Take 1.wav"),
    // or a full path (recovery copies point at the audio wherever it already is).
    juce::File clipFileFromText (const juce::File& songFolder, const juce::String& path)
    {
        return juce::File::isAbsolutePath (path) ? juce::File (path) : songFolder.getChildFile (path);
    }

    // Makes sure a clip's WAV lives inside this song's Audio folder, and returns
    // its path relative to the song folder, e.g. "Audio/Take 1.wav".
    juce::String storeClipInSong (const AudioClip& clip, const juce::File& songFile, const juce::String& nameHint)
    {
        const auto songFolder = songFile.getParentDirectory();
        const auto audioFolder = getAudioFolder (songFile);

        if (writingRecoveryCopy)
        {
            // A recovery copy leaves your audio where it is: just note the full path.
            if (! clip.file.existsAsFile())
                clip.saveToWavFile (audioFolder, nameHint); // (audio only in memory so far)
            return clip.file.getFullPathName();
        }

        if (! clip.file.isAChildOf (audioFolder) || ! clip.file.existsAsFile())
        {
            audioFolder.createDirectory();

            if (clip.file.existsAsFile())
            {
                // It's somewhere else. A take waiting in Recordings is MOVED in (no
                // duplicate left behind). A take from another song is COPIED, because
                // that song still needs its own file.
                const auto destination = audioFolder.getNonexistentChildFile (clip.file.getFileNameWithoutExtension(), ".wav");
                const bool fromRecordings = clip.file.isAChildOf (SongFile::getRecordingsFolder());

                if (fromRecordings ? clip.file.moveFileTo (destination) : clip.file.copyFileTo (destination))
                    clip.file = destination;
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

juce::File SongFile::getInstrumentsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("BandSketch")
               .getChildFile ("Instruments");
}

juce::String SongFile::instrumentToText (const juce::File& sfzFile)
{
    if (sfzFile == juce::File())
        return {};

    if (sfzFile.isAChildOf (getInstrumentsFolder()))
        return sfzFile.getRelativePathFrom (getInstrumentsFolder()).replaceCharacter ('\\', '/');

    return sfzFile.getFullPathName(); // somewhere else on this PC
}

juce::File SongFile::instrumentFromText (const juce::String& text)
{
    if (text.isEmpty())
        return {};

    return juce::File::isAbsolutePath (text) ? juce::File (text) : getInstrumentsFolder().getChildFile (text);
}

juce::File SongFile::getRecordingsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("BandSketch")
               .getChildFile ("Recordings");
}

namespace
{
    // Sends every WAV in `folder` that isn't in `filesInUse` to the Recycle Bin.
    void recycleUnusedTakes (const juce::File& folder, const juce::Array<juce::File>& filesInUse,
                             SongFile::CleanupReport& cleanup)
    {
        for (const auto& wav : folder.findChildFiles (juce::File::findFiles, false, "*.wav"))
        {
            if (filesInUse.contains (wav))
                continue;

            const auto size = wav.getSize();
            if (wav.moveToTrash())
            {
                ++cleanup.filesRecycled;
                cleanup.bytesRecycled += size;
            }
        }
    }
}


namespace
{
    // Check My Mix findings you said are fine: mixCheckOnPurpose="faderDown muted"
    void writeOnPurpose (juce::XmlElement& xml, const juce::StringArray& topics)
    {
        if (! topics.isEmpty())
            xml.setAttribute ("mixCheckOnPurpose", topics.joinIntoString (" "));
    }

    juce::StringArray readOnPurpose (const juce::XmlElement& xml)
    {
        auto topics = juce::StringArray::fromTokens (xml.getStringAttribute ("mixCheckOnPurpose"), " ", "");
        topics.removeEmptyStrings();
        return topics;
    }

    // <VolumeAutomation><Point beat="4" value="1"/><Point beat="8" value="0"/></VolumeAutomation>
    void writeAutomation (juce::XmlElement& trackXml, const AutomationPoints& points)
    {
        if (points.empty())
            return;
        auto* automationXml = trackXml.createNewChildElement ("VolumeAutomation");
        for (const auto& point : points)
        {
            auto* pointXml = automationXml->createNewChildElement ("Point");
            pointXml->setAttribute ("beat", point.beat);
            pointXml->setAttribute ("value", point.value);
        }
    }

    AutomationPoints readAutomation (const juce::XmlElement& trackXml)
    {
        AutomationPoints points;
        if (auto* automationXml = trackXml.getChildByName ("VolumeAutomation"))
            for (auto* pointXml : automationXml->getChildWithTagNameIterator ("Point"))
                points.push_back ({ juce::jmax (0.0, pointXml->getDoubleAttribute ("beat")),
                                    juce::jlimit (0.0f, 1.0f, (float) pointXml->getDoubleAttribute ("value", 1.0)) });
        AutomationCurve::sort (points);
        return points;
    }
}

juce::Result SongFile::save (const SongState& song, const juce::File& songFile, CleanupReport& cleanup)
{
    if (! songFile.getParentDirectory().createDirectory())
        return juce::Result::fail ("Couldn't create the folder " + songFile.getParentDirectory().getFullPathName());

    juce::XmlElement root ("BandSketchSong");
    root.setAttribute ("version", versionFor (song));
    root.setAttribute ("bpm", song.bpm);
    root.setAttribute ("timeSigNumerator", song.timeSigNumerator);
    root.setAttribute ("timeSigDenominator", song.timeSigDenominator);
    if (SongKey::isSet (song.key)) root.setAttribute ("key", SongKey::name (song.key)); // e.g. "C# minor"
    root.setAttribute ("cycleEnabled", song.cycleEnabled);
    if (! song.trackOrder.empty()) // the track order, top to bottom (e.g. "-1 0 -2 1")
    {
        juce::StringArray order;
        for (const int track : song.trackOrder)
            order.add (juce::String (track));
        root.setAttribute ("trackOrder", order.joinIntoString (" "));
    }
    if (song.masterVolume != 1.0f) root.setAttribute ("masterVolume", song.masterVolume);
    if (song.exportSilenceBefore > 0) root.setAttribute ("exportSilenceBefore", song.exportSilenceBefore);
    writeOnPurpose (root, song.mixCheckOnPurpose);
    root.setAttribute ("cycleStart", song.cycleStart);
    root.setAttribute ("cycleEnd", song.cycleEnd);
    for (const auto& section : song.sections)
    {
        auto* xml = root.createNewChildElement ("Section");
        xml->setAttribute ("name", section.name);
        xml->setAttribute ("start", section.start);
        xml->setAttribute ("length", section.length);
    }

    for (const auto& track : song.tracks)
    {
        auto* trackXml = root.createNewChildElement ("AudioTrack");
        trackXml->setAttribute ("name", track.name);
        trackXml->setAttribute ("volume", track.volume);
        if (track.pan != 0.0f) trackXml->setAttribute ("pan", track.pan);
        trackXml->setAttribute ("colour", TrackColours::toText (track.colour));
        trackXml->setAttribute ("smartControls", knobsToText (track.smartControls));
        if (track.pitchCorrection > 0.0f) trackXml->setAttribute ("pitchCorrection", juce::String (track.pitchCorrection, 2));
        if (! track.pitchLimitToKey) trackXml->setAttribute ("pitchLimitToKey", false);
        trackXml->setAttribute ("muted", track.muted);
        trackXml->setAttribute ("soloed", track.soloed);
        if (track.folded) trackXml->setAttribute ("folded", true);
        writeOnPurpose (*trackXml, track.mixCheckOnPurpose);
        if (track.inputChannel != 0) trackXml->setAttribute ("input", track.inputChannel + 1); // "Input 2" saves as 2
        writeAutomation (*trackXml, track.volumeAutomation);

        for (const auto& region : track.regions)
        {
            auto* regionXml = trackXml->createNewChildElement ("Region");
            regionXml->setAttribute ("name", region.name);
            regionXml->setAttribute ("file", storeClipInSong (*region.clip, songFile, region.name));
            regionXml->setAttribute ("startBeat", region.startBeat);
            regionXml->setAttribute ("clipOffset", juce::String (region.clipOffset)); // as text: XML has no 64-bit numbers
            regionXml->setAttribute ("length", juce::String (region.length));
            if (region.fadeIn > 0)  regionXml->setAttribute ("fadeIn", juce::String (region.fadeIn));
            if (region.fadeOut > 0) regionXml->setAttribute ("fadeOut", juce::String (region.fadeOut));
            // Its takes: <Take file="Audio/Take 3.wav" shift="0"/>, one each (see AudioRegion::Take).
            if (region.takes.size() > 1)
            {
                regionXml->setAttribute ("currentTake", region.currentTake);
                for (size_t t = 0; t < region.takes.size(); ++t)
                {
                    auto* takeXml = regionXml->createNewChildElement ("Take");
                    takeXml->setAttribute ("file", storeClipInSong (*region.takes[t].clip, songFile,
                                                                    region.name + " take " + juce::String ((int) t + 1)));
                    takeXml->setAttribute ("shift", juce::String (region.takes[t].shift));
                }
            }
        }
    }

    for (const auto& track : song.instrumentTracks)
    {
        auto* trackXml = root.createNewChildElement ("InstrumentTrack");
        trackXml->setAttribute ("name", track.name);
        trackXml->setAttribute ("volume", track.volume);
        if (track.pan != 0.0f) trackXml->setAttribute ("pan", track.pan);
        trackXml->setAttribute ("colour", TrackColours::toText (track.colour));
        trackXml->setAttribute ("instrument", track.instrument);
        trackXml->setAttribute ("smartControls", knobsToText (track.smartControls));
        trackXml->setAttribute ("muted", track.muted);
        trackXml->setAttribute ("soloed", track.soloed);
        if (track.folded) trackXml->setAttribute ("folded", true);
        writeOnPurpose (*trackXml, track.mixCheckOnPurpose);
        writeMidiRegions (*trackXml, track.regions);
        writeAutomation (*trackXml, track.volumeAutomation);

        if (::InstrumentTrack::isDrumKit (track.instrument))
        {
            auto* drummerXml = trackXml->createNewChildElement ("Drummer");
            drummerXml->setAttribute ("style", (int) track.drummer.style);
            if (track.drummer.groove != 0)
                drummerXml->setAttribute ("groove", track.drummer.groove);
            drummerXml->setAttribute ("busy", track.drummer.busy);
            if (track.drummer.hiHat != DrumGrooveSettings::HiHat::automatic)
                drummerXml->setAttribute ("hiHat", (int) track.drummer.hiHat);
            drummerXml->setAttribute ("loud", track.drummer.loud);
            drummerXml->setAttribute ("fillEvery", track.drummer.fillEvery);
            drummerXml->setAttribute ("variation", track.drummer.variation);
        }
    }

    if (! root.writeTo (songFile))
        return juce::Result::fail ("Couldn't write " + songFile.getFullPathName());

    if (writingRecoveryCopy)
        return juce::Result::ok(); // (a recovery copy never tidies anything away)

    // The song is safely written, so now tidy up. Which files does it use?
    juce::Array<juce::File> filesInUse;
    for (const auto& track : song.tracks)
        for (const auto& region : track.regions)
        {
            filesInUse.addIfNotAlreadyThere (region.clip->file);
            for (const auto& take : region.takes) // (every take, not just the one playing)
                filesInUse.addIfNotAlreadyThere (take.clip->file);
        }

    // Nothing is lost for good here: the clips are still in memory, so if you undo
    // a delete after saving, the next save simply writes the WAV file again.
    recycleUnusedTakes (getAudioFolder (songFile), filesInUse, cleanup);
    recycleUnusedTakes (getRecordingsFolder(), filesInUse, cleanup);

    return juce::Result::ok();
}

juce::Result SongFile::saveRecoveryCopy (const SongState& song, const juce::File& recoveryFile)
{
    writingRecoveryCopy = true;
    CleanupReport unused;
    const auto result = save (song, recoveryFile, unused);
    writingRecoveryCopy = false;
    return result;
}

juce::Result SongFile::load (const juce::File& songFile, SongState& song, juce::StringArray& warnings)
{
    const auto root = juce::XmlDocument::parse (songFile);
    if (root == nullptr || ! root->hasTagName ("BandSketchSong"))
        return juce::Result::fail (songFile.getFileName() + " isn't a BandSketch song.");

    if (root->getIntAttribute ("version") > currentVersion)
        return juce::Result::fail (songFile.getFileName() + " was made by a newer version of BandSketch.");

    // Too many tracks for this version? Don't open it: saving it again would lose the rest.
    const auto countTracks = [&root] (const char* tag)
    {
        int count = 0;
        for ([[maybe_unused]] auto* track : root->getChildWithTagNameIterator (tag))
            ++count;
        return count;
    };
    if (countTracks ("AudioTrack") > AudioTrackList::maxTracks || countTracks ("InstrumentTrack") > maxInstrumentTracks)
        return juce::Result::fail (songFile.getFileName() + " has more tracks than this version of BandSketch has room for ("
                                   + juce::String (AudioTrackList::maxTracks) + " audio and "
                                   + juce::String (maxInstrumentTracks) + " instrument tracks). A newer version may be able to open it.");

    song = {};
    song.bpm = root->getDoubleAttribute ("bpm", 120.0);
    song.timeSigNumerator = root->getIntAttribute ("timeSigNumerator", 4);
    song.timeSigDenominator = root->getIntAttribute ("timeSigDenominator", 4);
    song.key = SongKey::fromName (root->getStringAttribute ("key"));
    song.cycleEnabled = root->getBoolAttribute ("cycleEnabled");
    for (const auto& track : juce::StringArray::fromTokens (root->getStringAttribute ("trackOrder"), " ", ""))
        if (track.isNotEmpty())
            song.trackOrder.push_back (track.getIntValue());
    song.masterVolume = juce::jlimit (0.0f, 2.0f, (float) root->getDoubleAttribute ("masterVolume", 1.0));
    song.mixCheckOnPurpose = readOnPurpose (*root);
    song.exportSilenceBefore = juce::jlimit (0, LeadIn::maxSeconds, root->getIntAttribute ("exportSilenceBefore"));
    song.cycleStart = root->getDoubleAttribute ("cycleStart");
    song.cycleEnd = root->getDoubleAttribute ("cycleEnd");
    for (const auto* xml : root->getChildWithTagNameIterator ("Section"))
    {
        SongSection section;
        section.name = xml->getStringAttribute ("name");
        section.start = xml->getDoubleAttribute ("start");
        section.length = xml->getDoubleAttribute ("length");
        // (They're in order and never overlap; anything else has been damaged.)
        if (section.start >= SongSections::getEnd (song.sections) - SongSections::tiny && section.length > 0.0)
            song.sections.push_back (std::move (section));
    }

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
        track.pan = juce::jlimit (-1.0f, 1.0f, (float) trackXml->getDoubleAttribute ("pan", 0.0));
        track.colour = TrackColours::fromText (trackXml->getStringAttribute ("colour"), TrackColours::defaultAudio);
        track.smartControls = knobsFromText (trackXml->getStringAttribute ("smartControls"));
        track.muted = trackXml->getBoolAttribute ("muted");
        track.soloed = trackXml->getBoolAttribute ("soloed");
        track.folded = trackXml->getBoolAttribute ("folded");
        track.mixCheckOnPurpose = readOnPurpose (*trackXml);
        track.pitchCorrection = juce::jlimit (0.0f, 1.0f, (float) trackXml->getDoubleAttribute ("pitchCorrection", 0.0));
        track.pitchLimitToKey = trackXml->getBoolAttribute ("pitchLimitToKey", true);
        track.inputChannel = juce::jlimit (0, 1, trackXml->getIntAttribute ("input", 1) - 1);

        for (auto* regionXml : trackXml->getChildWithTagNameIterator ("Region"))
        {
            const auto path = regionXml->getStringAttribute ("file");

            if (loadedClips.find (path) == loadedClips.end())
            {
                const auto wavFile = clipFileFromText (songFolder, path);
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
            region.fadeIn  = juce::jlimit ((juce::int64) 0, region.length, regionXml->getStringAttribute ("fadeIn").getLargeIntValue());
            region.fadeOut = juce::jlimit ((juce::int64) 0, region.length, regionXml->getStringAttribute ("fadeOut").getLargeIntValue());

            // Takes. Now: one <Take> each. Older songs (loop recording only): numTakes
            // passes in this one clip, takeSpacing samples apart.
            const int savedCurrent = regionXml->getIntAttribute ("currentTake");
            if (regionXml->getChildByName ("Take") != nullptr)
            {
                int index = 0, current = -1;
                for (auto* takeXml : regionXml->getChildWithTagNameIterator ("Take"))
                {
                    const auto takePath = takeXml->getStringAttribute ("file");
                    if (loadedClips.find (takePath) == loadedClips.end())
                    {
                        loadedClips[takePath] = AudioClip::loadFromWavFile (clipFileFromText (songFolder, takePath));
                        if (loadedClips[takePath] == nullptr)
                            warnings.add (takePath);
                    }
                    const auto shift = takeXml->getStringAttribute ("shift").getLargeIntValue();
                    if (const auto takeClip = loadedClips[takePath]; takeClip != nullptr) // (a missing take is left out)
                    {
                        if (index == savedCurrent)
                            current = (int) region.takes.size();
                        region.takes.push_back ({ takeClip, shift });
                    }
                    ++index;
                }

                region.currentTake = juce::jmax (0, current);
                if (current < 0 || region.takes.size() < 2) // (can't line them up: just the playing one)
                {
                    region.takes.clear();
                    region.currentTake = 0;
                }
            }
            else if (const auto spacing = regionXml->getStringAttribute ("takeSpacing").getLargeIntValue(); spacing > 0)
            {
                const int numTakes = juce::jlimit (1, 999, regionXml->getIntAttribute ("numTakes", 1));
                if (numTakes > 1)
                {
                    for (int t = 0; t < numTakes; ++t)
                        region.takes.push_back ({ clip, t * spacing });
                    region.currentTake = juce::jlimit (0, numTakes - 1, savedCurrent);
                }
            }

            track.regions.push_back (region);
        }

        track.volumeAutomation = readAutomation (*trackXml);
        song.tracks.push_back (std::move (track));
    }

    for (auto* trackXml : root->getChildWithTagNameIterator ("InstrumentTrack"))
    {
        if ((int) song.instrumentTracks.size() >= maxInstrumentTracks)
            break;

        SongState::InstrumentTrack track;
        track.name = trackXml->getStringAttribute ("name", "Instrument " + juce::String (song.instrumentTracks.size() + 1));
        track.volume = (float) trackXml->getDoubleAttribute ("volume", 0.8);
        track.pan = juce::jlimit (-1.0f, 1.0f, (float) trackXml->getDoubleAttribute ("pan", 0.0));
        track.colour = TrackColours::fromText (trackXml->getStringAttribute ("colour"), TrackColours::defaultInstrument);
        track.instrument = trackXml->getStringAttribute ("instrument");
        track.smartControls = knobsFromText (trackXml->getStringAttribute ("smartControls"));
        track.muted = trackXml->getBoolAttribute ("muted");
        track.soloed = trackXml->getBoolAttribute ("soloed");
        track.folded = trackXml->getBoolAttribute ("folded");
        track.mixCheckOnPurpose = readOnPurpose (*trackXml);
        track.regions = readMidiRegions (*trackXml);
        track.volumeAutomation = readAutomation (*trackXml);
        if (auto* drummerXml = trackXml->getChildByName ("Drummer"))
        {
            track.drummer.style = (DrumGrooveSettings::Style) juce::jlimit (0, DrumGrooveSettings::numStyles - 1, drummerXml->getIntAttribute ("style"));
            track.drummer.busy = (float) juce::jlimit (0.0, 1.0, drummerXml->getDoubleAttribute ("busy", 0.5));
            track.drummer.loud = (float) juce::jlimit (0.0, 1.0, drummerXml->getDoubleAttribute ("loud", 0.6));
            track.drummer.hiHat = (DrumGrooveSettings::HiHat) juce::jlimit (0, DrumGrooveSettings::numHiHats - 1, drummerXml->getIntAttribute ("hiHat", 0));
            const int fills = drummerXml->getIntAttribute ("fillEvery", 4);
            track.drummer.fillEvery = fills == 0 || fills == 8 ? fills : 4;
            track.drummer.variation = juce::jlimit (0, 9999, drummerXml->getIntAttribute ("variation"));
            track.drummer.groove = juce::jlimit (0, DrumGroove::getNumGrooves (track.drummer.style), drummerXml->getIntAttribute ("groove", 0));
        }
        song.instrumentTracks.push_back (std::move (track));
    }

    // A version 1 song: its one Piano track becomes instrument track 1.
    if (auto* pianoXml = root->getChildByName ("PianoTrack"); pianoXml != nullptr && song.instrumentTracks.empty())
    {
        SongState::InstrumentTrack piano;
        piano.volume = (float) root->getDoubleAttribute ("pianoVolume", 0.8);
        piano.instrument = root->getStringAttribute ("pianoInstrument");
        piano.smartControls = knobsFromText (root->getStringAttribute ("pianoSmartControls"));
        piano.muted = root->getBoolAttribute ("pianoMuted");
        piano.soloed = root->getBoolAttribute ("pianoSoloed");
        piano.regions = readMidiRegions (*pianoXml);
        song.instrumentTracks.push_back (std::move (piano));
    }

    if (song.instrumentTracks.empty())
        song.instrumentTracks.emplace_back(); // always at least one instrument track (a Piano)

    if (song.tracks.empty())
        song.tracks.push_back ({ "Audio 1", 1.0f, {} }); // always at least one audio track

    return juce::Result::ok();
}
