#include "SpeakerCheck.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #include <propidl.h>
 #pragma comment (lib, "ole32.lib")

namespace
{
    template <typename Type>
    struct ComPointer // lets go of a Windows object when it's done with
    {
        ~ComPointer() { if (object != nullptr) object->Release(); }
        Type* operator->() const { return object; }
        Type* object = nullptr;
    };

    constexpr PROPERTYKEY nameKey { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };
    constexpr PROPERTYKEY busKey  { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 24 };
    constexpr PROPERTYKEY kindKey { { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 0 };

    juce::String readText (IPropertyStore& properties, const PROPERTYKEY& key)
    {
        PROPVARIANT value;
        PropVariantInit (&value);
        juce::String text;
        if (SUCCEEDED (properties.GetValue (key, &value)) && value.vt == VT_LPWSTR)
            text = juce::String (value.pwszVal);
        PropVariantClear (&value);
        return text;
    }

    int readNumber (IPropertyStore& properties, const PROPERTYKEY& key)
    {
        PROPVARIANT value;
        PropVariantInit (&value);
        const int number = SUCCEEDED (properties.GetValue (key, &value)) && value.vt == VT_UI4 ? (int) value.ulVal : -1;
        PropVariantClear (&value);
        return number;
    }

    // Calls use (device, properties) with the device of that name, if Windows has it.
    template <typename Use>
    void withDevice (IMMDeviceEnumerator& devices, EDataFlow direction, const juce::String& name, Use use)
    {
        ComPointer<IMMDeviceCollection> all;
        UINT count = 0;
        if (FAILED (devices.EnumAudioEndpoints (direction, DEVICE_STATE_ACTIVE, &all.object)) || FAILED (all->GetCount (&count)))
            return;

        for (UINT i = 0; i < count; ++i)
        {
            ComPointer<IMMDevice> device;
            ComPointer<IPropertyStore> properties;
            if (SUCCEEDED (all->Item (i, &device.object)) && SUCCEEDED (device->OpenPropertyStore (STGM_READ, &properties.object))
                 && readText (*properties.object, nameKey).trim() == name.trim())
            {
                use (*device.object, *properties.object);
                return;
            }
        }
    }

    SpeakerCheck::Device findDevice (IMMDeviceEnumerator& devices, EDataFlow direction, const juce::String& name)
    {
        SpeakerCheck::Device found; // (stays empty if it's not a Windows device: an ASIO driver, say)
        withDevice (devices, direction, name, [&] (IMMDevice&, IPropertyStore& properties)
        {
            found = { readNumber (properties, kindKey), readText (properties, busKey) };
        });
        return found;
    }

    bool isFree (IMMDeviceEnumerator& devices, EDataFlow direction, const juce::String& name)
    {
        bool free = true;
        withDevice (devices, direction, name, [&] (IMMDevice& device, IPropertyStore&)
        {
            // Open it like any program would, but never start it.
            ComPointer<IAudioClient> client;
            WAVEFORMATEX* format = nullptr;
            free = SUCCEEDED (device.Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, (void**) &client.object))
                    && SUCCEEDED (client->GetMixFormat (&format))
                    && SUCCEEDED (client->Initialize (AUDCLNT_SHAREMODE_SHARED, 0, 0, 0, format, nullptr));
            CoTaskMemFree (format);
        });
        return free;
    }
}

bool SpeakerCheck::isRecordingWithoutHeadphones (const juce::String& inputDevice, const juce::String& outputDevice)
{
    ComPointer<IMMDeviceEnumerator> devices;
    if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &devices.object)))
        return false;

    return isJustTheComputer (findDevice (*devices.object, eCapture, inputDevice),
                              findDevice (*devices.object, eRender, outputDevice));
}

bool SpeakerCheck::areFree (const juce::String& inputDevice, const juce::String& outputDevice)
{
    const bool started = SUCCEEDED (CoInitializeEx (nullptr, COINIT_MULTITHREADED));
    bool free = true;
    {
        ComPointer<IMMDeviceEnumerator> devices;
        if (SUCCEEDED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &devices.object)))
            free = isFree (*devices.object, eRender, outputDevice) && isFree (*devices.object, eCapture, inputDevice);
    }
    if (started)
        CoUninitialize();
    return free;
}

#else

bool SpeakerCheck::areFree (const juce::String&, const juce::String&) { return true; }
bool SpeakerCheck::isRecordingWithoutHeadphones (const juce::String&, const juce::String&) { return false; }

#endif
