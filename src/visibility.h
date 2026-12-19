#pragma once

// Windows 11 creates the per-icon record asynchronously. Never create a
// guessed entry, change another application, or continuously enforce a choice.
namespace visibility {
constexpr wchar_t base[] = L"Control Panel\\NotifyIconSettings";
constexpr UINT retryTimer = 4;
int attempts;

bool matches(const wchar_t* path, const wchar_t* exe) {
    if (CompareStringOrdinal(path, -1, exe, -1, TRUE) == CSTR_EQUAL) return true;
    // Explorer can abbreviate Program Files and other known folders as {GUID}.
    if (path[0] != L'{' || wcslen(path) < 40 || path[37] != L'}' || path[38] != L'\\')
        return false;
    wchar_t prefix[39];
    StringCchCopyNW(prefix, ARRAYSIZE(prefix), path, 38);
    GUID folder{};
    if (FAILED(CLSIDFromString(prefix, &folder))) return false;
    PWSTR directory = nullptr;
    if (FAILED(SHGetKnownFolderPath(folder, KF_FLAG_DONT_VERIFY, nullptr, &directory))) return false;
    int length = lstrlenW(directory);
    bool same = lstrlenW(exe) > length &&
                CompareStringOrdinal(directory, length, exe, length, TRUE) == CSTR_EQUAL &&
                CompareStringOrdinal(path+38, -1, exe+length, -1, TRUE) == CSTR_EQUAL;
    CoTaskMemFree(directory);
    return same;
}

bool promote(HKEY parent, const wchar_t* exe) {
    wchar_t entry[128];
    for (DWORD i = 0; ; ++i) {
        DWORD count = ARRAYSIZE(entry);
        LONG status = RegEnumKeyExW(parent, i, entry, &count, nullptr, nullptr, nullptr, nullptr);
        if (status != ERROR_SUCCESS) return false;
        wchar_t candidate[32768], expanded[32768];
        DWORD size = sizeof(candidate), type = 0;
        if (RegGetValueW(parent, entry, L"ExecutablePath",
                         RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND,
                         &type, candidate, &size)) continue;
        const wchar_t* path = candidate;
        if (type == REG_EXPAND_SZ) {
            DWORD length = ExpandEnvironmentStringsW(candidate, expanded, ARRAYSIZE(expanded));
            if (!length || length > ARRAYSIZE(expanded)) continue;
            path = expanded;
        }
        if (!matches(path, exe)) continue;
        DWORD id = 0;
        size = sizeof(id);
        if (!RegGetValueW(parent, entry, L"UID", RRF_RT_REG_DWORD, nullptr, &id, &size)
                && id != 1) continue;
        HKEY key;
        if (RegOpenKeyExW(parent, entry, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key)) continue;
        DWORD value = 0;
        bool ok = (readNumber(key, L"IsPromoted", value) && value == 1) ||
                  writeNumber(key, L"IsPromoted", 1);
        RegCloseKey(key);
        if (ok) return true;
    }
}

void request(HWND window, const wchar_t* ini) {
    if (attempts >= 8 || GetPrivateProfileIntW(L"MiniBin", L"TrayPlacementDone", 0, ini)) return;
    ++attempts;
    wchar_t exe[32768];
    DWORD length = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    HKEY parent;
    if (length && length < ARRAYSIZE(exe) &&
        !RegOpenKeyExW(HKEY_CURRENT_USER, base, 0, KEY_READ, &parent)) {
        bool ok = promote(parent, exe);
        RegCloseKey(parent);
        if (ok) {
            attempts = 8;
            WritePrivateProfileStringW(L"MiniBin", L"TrayPlacementDone", L"1", ini);
            return;
        }
    }
    if (attempts < 8) SetTimer(window, retryTimer, 1500, nullptr);
}
}
