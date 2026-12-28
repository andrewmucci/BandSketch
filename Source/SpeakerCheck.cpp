#include "SpeakerCheck.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <mmdeviceapi.h>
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

    SpeakerCheck::Device findDevice (IMMDeviceEnumerator& devices, EDataFlow direction, const juce::String& name)
    {
        ComPointer<IMMDeviceCollection> all;
        UINT count = 0;
        if (FAILED (devices.EnumAudioEndpoints (direction, DEVICE_STATE_ACTIVE, &all.object)) || FAILED (all->GetCount (&count)))
            return {};

        for (UINT i = 0; i < count; ++i)
        {
            ComPointer<IMMDevice> device;
            ComPointer<IPropertyStore> properties;
            if (SUCCEEDED (all->Item (i, &device.object)) && SUCCEEDED (device->OpenPropertyStore (STGM_READ, &properties.object))
                 && readText (*properties.object, nameKey).trim() == name.trim())
                return { readNumber (*properties.object, kindKey), readText (*properties.object, busKey) };
        }
        return {}; // (not a Windows device: an ASIO driver, say)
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

#else

bool SpeakerCheck::isRecordingWithoutHeadphones (const juce::String&, const juce::String&) { return false; }

#endif
