#include "Mp3Writer.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <mfapi.h>
 #include <mfidl.h>
 #include <mfreadwrite.h>
 #include <mferror.h>
 #pragma comment (lib, "mfplat.lib")
 #pragma comment (lib, "mfreadwrite.lib")
 #pragma comment (lib, "mfuuid.lib")
 #pragma comment (lib, "ole32.lib")
#endif

namespace
{
#if JUCE_WINDOWS
    // Releases a COM object when it goes out of scope (like a tiny smart pointer).
    template <typename T>
    struct Com
    {
        T* p = nullptr;
        ~Com() { if (p != nullptr) p->Release(); }
        T** operator&() { return &p; }
        T* operator->() const { return p; }
        operator T*() const { return p; }
    };

    // Media Foundation (and COM, which it's built on) must be started on the
    // thread that uses it, and stopped again afterwards.
    struct MediaFoundationScope
    {
        MediaFoundationScope()
        {
            const auto com = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            comStarted = SUCCEEDED (com); // (already started differently on this thread is fine too)
            started = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
        }
        ~MediaFoundationScope()
        {
            if (started) MFShutdown();
            if (comStarted) CoUninitialize();
        }
        bool started = false, comStarted = false;
    };
#endif
}

bool Mp3Writer::isAvailable()
{
#if JUCE_WINDOWS
    MediaFoundationScope mf;
    if (! mf.started)
        return false;

    MFT_REGISTER_TYPE_INFO output { MFMediaType_Audio, MFAudioFormat_MP3 };
    IMFActivate** found = nullptr;
    UINT32 count = 0;
    if (FAILED (MFTEnumEx (MFT_CATEGORY_AUDIO_ENCODER, MFT_ENUM_FLAG_ALL, nullptr, &output, &found, &count)))
        return false;
    for (UINT32 i = 0; i < count; ++i)
        found[i]->Release();
    CoTaskMemFree (found);
    return count > 0;
#else
    return false;
#endif
}

juce::String Mp3Writer::write (const juce::AudioBuffer<float>& input, double sampleRate, const juce::File& file,
                               const std::function<bool (double)>& progress)
{
#if JUCE_WINDOWS
    // --- MP3 only allows 32, 44.1 and 48 kHz: convert anything else to 48 kHz ---
    const juce::AudioBuffer<float>* audio = &input;
    juce::AudioBuffer<float> converted;
    int rate = (int) std::round (sampleRate);
    if (rate != 44100 && rate != 48000 && rate != 32000)
    {
        const double ratio = sampleRate / 48000.0; // input samples per output sample
        const int outLength = (int) std::ceil (input.getNumSamples() / ratio);
        converted.setSize (2, outLength);
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::WindowedSincInterpolator interpolator;
            interpolator.process (ratio, input.getReadPointer (juce::jmin (ch, input.getNumChannels() - 1)),
                                  converted.getWritePointer (ch), outLength, input.getNumSamples(), 0);
        }
        audio = &converted;
        rate = 48000;
    }

    MediaFoundationScope mf;
    if (! mf.started)
        return "Windows' media features couldn't start, so MP3 isn't available. Try exporting as WAV.";

    file.deleteFile();

    // The file: an MP3 file, whatever its name says.
    Com<IMFAttributes> attributes;
    MFCreateAttributes (&attributes, 1);
    attributes->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MP3);

    Com<IMFSinkWriter> writer;
    if (FAILED (MFCreateSinkWriterFromURL (file.getFullPathName().toWideCharPointer(), nullptr, attributes, &writer)))
        return "Couldn't create " + file.getFullPathName() + ". Is it open in another program?";

    // What comes out: 320 kbps stereo MP3.
    Com<IMFMediaType> outType;
    MFCreateMediaType (&outType);
    outType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    outType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_MP3);
    outType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    outType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    outType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bitRateKbps * 1000 / 8);
    DWORD stream = 0;
    if (FAILED (writer->AddStream (outType, &stream)))
        return "Windows' MP3 encoder isn't available on this PC (some Windows editions leave it out). Try exporting as WAV.";

    // What goes in: 16-bit stereo (what MP3 encoders take).
    Com<IMFMediaType> inType;
    MFCreateMediaType (&inType);
    inType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    inType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
    inType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
    inType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2);
    inType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    inType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
    inType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) rate * 4);
    if (FAILED (writer->SetInputMediaType (stream, inType, nullptr)))
        return "Windows' MP3 encoder didn't accept the audio (" + juce::String (rate) + " Hz). Try exporting as WAV.";

    if (FAILED (writer->BeginWriting()))
        return "Couldn't start writing " + file.getFullPathName() + ".";

    // Hand it the audio in chunks of about a tenth of a second. Floats become
    // 16-bit numbers, with a whisper of "dither" noise so quiet endings
    // (fade-outs, reverb tails) stay smooth instead of turning grainy.
    const int total = audio->getNumSamples();
    const int chunk = rate / 10;
    juce::Random random;
    const auto* left = audio->getReadPointer (0);
    const auto* right = audio->getReadPointer (juce::jmin (1, audio->getNumChannels() - 1));

    for (int start = 0; start < total; start += chunk)
    {
        if (progress && ! progress ((double) start / total))
        {
            writer.p->Release(); writer.p = nullptr; // (stop without finishing)
            file.deleteFile();
            return "cancelled";
        }

        const int frames = juce::jmin (chunk, total - start);
        Com<IMFMediaBuffer> buffer;
        if (FAILED (MFCreateMemoryBuffer ((DWORD) frames * 4, &buffer)))
            return "Out of memory while writing the MP3.";

        BYTE* bytes = nullptr;
        buffer->Lock (&bytes, nullptr, nullptr);
        auto* out = reinterpret_cast<int16_t*> (bytes);
        for (int i = 0; i < frames; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const float dither = (random.nextFloat() - random.nextFloat()) / 32768.0f;
                const float v = juce::jlimit (-1.0f, 1.0f, (ch == 0 ? left : right)[start + i] + dither);
                out[i * 2 + ch] = (int16_t) std::lrint (v * 32767.0f);
            }
        }
        buffer->Unlock();
        buffer->SetCurrentLength ((DWORD) frames * 4);

        Com<IMFSample> sample;
        MFCreateSample (&sample);
        sample->AddBuffer (buffer);
        sample->SetSampleTime ((LONGLONG) start * 10000000 / rate);     // (in 100-nanosecond units)
        sample->SetSampleDuration ((LONGLONG) frames * 10000000 / rate);
        if (FAILED (writer->WriteSample (stream, sample)))
            return "Writing the MP3 failed part-way. Is the disk full?";
    }

    if (FAILED (writer->Finalize()))
        return "Couldn't finish the MP3 file.";
    if (progress)
        progress (1.0);
    return {};
#else
    juce::ignoreUnused (input, sampleRate, file, progress);
    return "MP3 export needs Windows.";
#endif
}
