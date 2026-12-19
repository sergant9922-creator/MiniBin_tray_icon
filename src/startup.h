#pragma once

namespace startup {
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t name[] = L"MiniBin.Tray";

// A quoted path keeps spaces in the executable name and directory intact.
bool configure(const wchar_t* key, const wchar_t* exe, bool enable) {
    wchar_t command[MAX_PATH];
    if (FAILED(StringCchPrintfW(command, ARRAYSIZE(command), L"\"%s\"", exe))) return false;
    wchar_t existing[MAX_PATH];
    DWORD size = sizeof(existing);
    LONG status = RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ,
                               nullptr, existing, &size);
    if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) return false;
    bool present = status == ERROR_SUCCESS;
    if (present && !lstrcmpiW(existing, command)) {
        if (enable) return true;
        return RegDeleteKeyValueW(HKEY_CURRENT_USER, key, name) == ERROR_SUCCESS;
    }
    if (!enable) return true; // Leave another copy's registration alone.
    return RegSetKeyValueW(HKEY_CURRENT_USER, key, name, REG_SZ, command,
                           (lstrlenW(command)+1)*sizeof(wchar_t)) == ERROR_SUCCESS;
}
}
