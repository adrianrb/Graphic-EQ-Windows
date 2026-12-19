// Utilidades de erro do WASAPI.
#pragma once
#include <windows.h>

#include <string>

namespace audio {

inline std::wstring HresultMessage(HRESULT hr) {
    wchar_t* buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER |
                        FORMAT_MESSAGE_FROM_SYSTEM |
                        FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD len = FormatMessageW(
        flags, nullptr, static_cast<DWORD>(hr),
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);

    std::wstring text;
    if (len > 0 && buffer) {
        text.assign(buffer, len);
        while (!text.empty() &&
               (text.back() == L'\r' || text.back() == L'\n' ||
                text.back() == L' ')) {
            text.pop_back();
        }
    } else {
        wchar_t code[32];
        swprintf(code, 32, L"0x%08lX", static_cast<unsigned long>(hr));
        text = L"erro ";
        text += code;
    }
    if (buffer) {
        LocalFree(buffer);
    }
    return text;
}

}  // namespace audio
