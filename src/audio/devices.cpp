#include "audio/devices.h"

#include <mmdeviceapi.h>
#include <propsys.h>
#include <propvarutil.h>

#include <algorithm>
#include <cwctype>

#include "audio/win_util.h"

namespace audio {

namespace {

// O MinGW-w64 declara PKEY_Device_FriendlyName sem instanciá-la; definir a
// chave localmente evita depender de INITGUID ou de uma lib extra.
const PROPERTYKEY kFriendlyName = {
    { 0xa45c254e, 0xdf1c, 0x4efd,
      { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } },
    14
};

std::wstring FriendlyName(IMMDevice* device) {
    if (!device) {
        return std::wstring();
    }
    IPropertyStore* props = nullptr;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &props)) || !props) {
        return std::wstring();
    }

    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring name;
    if (SUCCEEDED(props->GetValue(kFriendlyName, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) {
        name = value.pwszVal;
    }
    PropVariantClear(&value);
    props->Release();
    return name;
}

std::wstring ToLower(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return text;
}

bool Contains(const std::wstring& text, const wchar_t* needle) {
    return text.find(needle) != std::wstring::npos;
}

IMMDeviceEnumerator* CreateEnumerator(std::wstring* error) {
    IMMDeviceEnumerator* enumerator = nullptr;
    const HRESULT hr = CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        if (error) {
            *error = L"Falha ao enumerar os dispositivos de áudio: " +
                     HresultMessage(hr);
        }
        return nullptr;
    }
    return enumerator;
}

}  // namespace

std::vector<DeviceInfo> ListDevices(bool capture, std::wstring* error) {
    std::vector<DeviceInfo> result;
    if (error) {
        error->clear();
    }

    IMMDeviceEnumerator* enumerator = CreateEnumerator(error);
    if (!enumerator) {
        return result;
    }

    IMMDeviceCollection* collection = nullptr;
    HRESULT hr = enumerator->EnumAudioEndpoints(
        capture ? eCapture : eRender, DEVICE_STATE_ACTIVE, &collection);
    if (FAILED(hr) || !collection) {
        if (error) {
            *error = std::wstring(capture ? L"Falha ao listar as entradas: "
                                          : L"Falha ao listar as saídas: ") +
                     HresultMessage(hr);
        }
        enumerator->Release();
        return result;
    }

    UINT count = 0;
    collection->GetCount(&count);
    result.reserve(count);

    for (UINT i = 0; i < count; ++i) {
        IMMDevice* device = nullptr;
        if (FAILED(collection->Item(i, &device)) || !device) {
            continue;
        }

        LPWSTR id = nullptr;
        if (SUCCEEDED(device->GetId(&id)) && id) {
            DeviceInfo info;
            info.id = id;
            info.name = FriendlyName(device);
            if (info.name.empty()) {
                info.name = L"Dispositivo sem nome";
            }
            result.push_back(std::move(info));
            CoTaskMemFree(id);
        }
        device->Release();
    }

    collection->Release();
    enumerator->Release();
    return result;
}

std::wstring DeviceName(const std::wstring& id, bool capture,
                        std::wstring* error) {
    if (error) {
        error->clear();
    }
    if (id.empty()) {
        return std::wstring();
    }

    IMMDeviceEnumerator* enumerator = CreateEnumerator(error);
    if (!enumerator) {
        return std::wstring();
    }

    IMMDevice* device = nullptr;
    const HRESULT hr = enumerator->GetDevice(id.c_str(), &device);
    std::wstring name;
    if (SUCCEEDED(hr) && device) {
        name = FriendlyName(device);
        device->Release();
    } else if (error) {
        *error = std::wstring(capture ? L"Entrada indisponível: "
                                      : L"Output unavailable: ") +
                 HresultMessage(hr);
    }
    enumerator->Release();
    return name;
}

std::wstring DefaultRenderId(std::wstring* error) {
    if (error) {
        error->clear();
    }

    IMMDeviceEnumerator* enumerator = CreateEnumerator(error);
    if (!enumerator) {
        return std::wstring();
    }

    IMMDevice* device = nullptr;
    const HRESULT hr =
        enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    std::wstring id;
    if (SUCCEEDED(hr) && device) {
        LPWSTR raw = nullptr;
        if (SUCCEEDED(device->GetId(&raw)) && raw) {
            id = raw;
            CoTaskMemFree(raw);
        }
        device->Release();
    } else if (error) {
        *error = L"Default output unavailable: " + HresultMessage(hr);
    }
    enumerator->Release();
    return id;
}

bool LooksLikeVirtual(const std::wstring& name) {
    const std::wstring lower = ToLower(name);
    return Contains(lower, L"cable") || Contains(lower, L"vb-audio") ||
           Contains(lower, L"voicemeeter") || Contains(lower, L"virtual");
}

std::wstring AutoSelectCapture(const std::vector<DeviceInfo>& devices) {
    // Prefere a ponta de captura do VB-Cable (CABLE Output).
    for (const DeviceInfo& device : devices) {
        if (Contains(ToLower(device.name), L"cable output")) {
            return device.id;
        }
    }
    for (const DeviceInfo& device : devices) {
        if (Contains(ToLower(device.name), L"cable")) {
            return device.id;
        }
    }
    return devices.empty() ? std::wstring() : devices.front().id;
}

std::wstring AutoSelectRender(const std::vector<DeviceInfo>& devices) {
    std::wstring error;
    const std::wstring defaultId = DefaultRenderId(&error);
    if (!defaultId.empty()) {
        for (const DeviceInfo& device : devices) {
            if (device.id == defaultId && !LooksLikeVirtual(device.name)) {
                return device.id;
            }
        }
    }
    for (const DeviceInfo& device : devices) {
        if (!LooksLikeVirtual(device.name)) {
            return device.id;
        }
    }
    return devices.empty() ? std::wstring() : devices.front().id;
}

}  // namespace audio
