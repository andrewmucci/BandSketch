# ---------------------------------------------------------------------------
# Plain mic sound: laptops clean up their built-in microphone for video calls (noise
# suppression, echo cancellation). That's bad for music: it swallows guitar, held notes
# and quiet endings. Windows lets an app ask for the plain ("raw") sound instead, but
# JUCE 9.0.7 has no setting for it.
#
# So this makes a copy of JUCE's audio device code inside the build folder, adds the
# request to the copy, and builds BandSketch with that. JUCE itself is never changed.
#
# Only built-in mics (and mics plugged into the PC's own mic socket) are asked for plain
# sound. USB mics and interfaces open exactly as before, so their measured recording
# delays stay right.
# ---------------------------------------------------------------------------
file(TO_CMAKE_PATH "${JUCE_DIR}/modules/juce_audio_devices" from) # (GitHub's paths have backslashes)
set(to   "${CMAKE_CURRENT_BINARY_DIR}/PlainMicSound/juce_audio_devices")
set(wasapi "native/juce_WASAPI_windows.cpp")
file(COPY "${from}/" DESTINATION "${to}" PATTERN "juce_WASAPI_windows.cpp" EXCLUDE) # (that one is written below)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${from}/${wasapi}")
file(READ "${from}/${wasapi}" code)
string(REPLACE "\r\n" "\n" code "${code}")

# Replaces text that must be there exactly once: if a newer JUCE changed it, stop and say so.
function(bandsketch_replace_once old new)
    string(FIND "${code}" "${old}" first)
    string(FIND "${code}" "${old}" last REVERSE)
    if (first EQUAL -1 OR NOT first EQUAL last)
        message(FATAL_ERROR "PlainMicSound.cmake: JUCE's ${wasapi} has changed, so check this file. Looked for:\n${old}")
    endif()
    string(REPLACE "${old}" "${new}" changed "${code}")
    set(code "${changed}" PARENT_SCOPE)
endfunction()

# 1. How to spot a built-in mic, and how to ask for its plain sound.
bandsketch_replace_once([[static bool isExclusiveMode (WASAPIDeviceMode deviceMode) noexcept
]] [[// (Added by BandSketch, see CMake/PlainMicSound.cmake)
static bool isBuiltInMicWithPlainSound (const ComSmartPtr<IMMDevice>& device)
{
    if (device == nullptr || getDataFlow (device) != eCapture)
        return false;

    ComSmartPtr<IPropertyStore> properties;
    if (FAILED (device->OpenPropertyStore (STGM_READ, properties.resetAndGetPointerAddress())))
        return false;

    const PROPERTYKEY formFactor   { { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 0 };
    const PROPERTYKEY connection   { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 24 };
    const PROPERTYKEY rawSupported { { 0x8943b373, 0x388c, 0x4395, { 0xb5, 0x57, 0xbc, 0x6d, 0xba, 0xff, 0xaf, 0xdb } }, 2 };

    PROPVARIANT value;
    zerostruct (value);
    const bool isMic = SUCCEEDED (properties->GetValue (formFactor, &value))
                        && value.vt == VT_UI4 && (value.ulVal == 4 || value.ulVal == 5); // a microphone, or a headset's
    PropVariantClear (&value);

    zerostruct (value);
    const bool hasPlainSound = SUCCEEDED (properties->GetValue (rawSupported, &value))
                                && value.vt == VT_BOOL && value.boolVal != VARIANT_FALSE;
    PropVariantClear (&value);

    zerostruct (value);
    String bus;
    if (SUCCEEDED (properties->GetValue (connection, &value)) && value.vt == VT_LPWSTR)
        bus = value.pwszVal;
    PropVariantClear (&value);

    return isMic && hasPlainSound && bus.isNotEmpty()
            && ! bus.startsWithIgnoreCase ("USB") && ! bus.startsWithIgnoreCase ("BTH"); // (BTH: Bluetooth)
}

static bool askForPlainSound (ComSmartPtr<IAudioClient>& client)
{
    // JUCE's AudioClientProperties is the Windows 8.0 one, without the options.
    struct { UINT32 size; BOOL offload; AUDIO_STREAM_CATEGORY category; int options; }
        wanted { 16, FALSE, AudioCategory_Other, 1 /*AUDCLNT_STREAMOPTIONS_RAW*/ };
    static_assert (sizeof (wanted) == 16);

    if (auto client2 = client.getInterface<IAudioClient2>())
        return SUCCEEDED (client2->SetClientProperties (reinterpret_cast<const AudioClientProperties*> (&wanted)));

    return false;
}

static bool isExclusiveMode (WASAPIDeviceMode deviceMode) noexcept
]])

# 2. Ask every time such a mic is opened.
bandsketch_replace_once([[                                          nullptr, (void**) newClient.resetAndGetPointerAddress()));

        return newClient;
]] [[                                          nullptr, (void**) newClient.resetAndGetPointerAddress()));

        if (newClient != nullptr && wantsPlainSound && ! isExclusiveMode (deviceMode)
             && isBuiltInMicWithPlainSound (device) && ! askForPlainSound (newClient))
        {
            // It said no, so start again without asking.
            wantsPlainSound = false;
            return createClient();
        }

        return newClient;
]])

# 3. If the mic won't open that way, open it the ordinary way: any sound beats none.
bandsketch_replace_once([[        if (client == nullptr || ! tryInitialisingWithBufferSize (bufferSizeSamples))
            return false;
]] [[        if (client == nullptr || ! tryInitialisingWithBufferSize (bufferSizeSamples))
        {
            if (! wantsPlainSound || ! isBuiltInMicWithPlainSound (device))
                return false;

            wantsPlainSound = false;
            client = nullptr;
            client = createClient();

            if (client == nullptr || ! tryInitialisingWithBufferSize (bufferSizeSamples))
                return false;
        }
]])
bandsketch_replace_once([[    WASAPIDeviceMode deviceMode;

    WASAPIDeviceBaseDelegate& delegate;
]] [[    WASAPIDeviceMode deviceMode;
    bool wantsPlainSound = true; // (added by BandSketch)

    WASAPIDeviceBaseDelegate& delegate;
]])

file(CONFIGURE OUTPUT "${to}/${wasapi}" CONTENT "${code}" @ONLY NEWLINE_STYLE UNIX)

# Build with the copy: swap the one file that pulls in all of the module's code.
get_target_property(sources juce_audio_devices INTERFACE_SOURCES)
string(REPLACE "${from}/juce_audio_devices.cpp" "${to}/juce_audio_devices.cpp" swapped "${sources}")
if (swapped STREQUAL sources)
    message(FATAL_ERROR "PlainMicSound.cmake: couldn't find juce_audio_devices.cpp among JUCE's files:\n${sources}")
endif()
set_target_properties(juce_audio_devices PROPERTIES INTERFACE_SOURCES "${swapped}")
