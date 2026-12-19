#pragma once

constexpr UINT limits[] = {5, 10, 15, 20, 25, 50};
constexpr UINT firstLimit = 100;
constexpr unsigned long long MiB = 1ULL << 20;
constexpr wchar_t bucket[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\BitBucket\\Volume\\";

struct SystemDisk {
    unsigned long long bytes = 0;
    wchar_t key[256]{};

    DWORD megabytes(UINT percent) const {
        auto mb = threshold(bytes, percent) / MiB;
        return mb && mb <= INT_MAX ? static_cast<DWORD>(mb) : 0;
    }
};

SystemDisk systemDisk() {
    SystemDisk disk;
    wchar_t path[MAX_PATH], volume[MAX_PATH];
    UINT length = GetSystemWindowsDirectoryW(path, ARRAYSIZE(path));
    if (length < 3 || length >= ARRAYSIZE(path) || path[1] != L':') return disk;
    path[3] = 0;
    ULARGE_INTEGER total{};
    if (GetDiskFreeSpaceExW(path, nullptr, &total, nullptr)) disk.bytes = total.QuadPart;
    if (!GetVolumeNameForVolumeMountPointW(path, volume, ARRAYSIZE(volume))) return disk;
    wchar_t* id = wcschr(volume, L'{');
    if (!id || wcslen(id) != 39 || id[37] != L'}' || id[38] != L'\\') return disk;
    id[38] = 0;
    StringCchPrintfW(disk.key, ARRAYSIZE(disk.key), L"%s%s", bucket, id);
    return disk;
}

bool readNumber(HKEY key, const wchar_t* name, DWORD& number) {
    DWORD size = sizeof(number);
    return RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &number, &size) == ERROR_SUCCESS;
}

DWORD currentLimit(const SystemDisk& disk) {
    HKEY key;
    if (!disk.key[0] || RegOpenKeyExW(HKEY_CURRENT_USER, disk.key, 0, KEY_QUERY_VALUE, &key))
        return 0;
    DWORD bypass = 0, mb = 0;
    readNumber(key, L"NukeOnDelete", bypass);
    if (!bypass) readNumber(key, L"MaxCapacity", mb);
    RegCloseKey(key);
    return mb <= INT_MAX ? mb : 0;
}

bool writeNumber(HKEY key, const wchar_t* name, DWORD number) {
    return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&number),
                          sizeof(number)) == ERROR_SUCCESS;
}

// Windows stores each user's quota separately for each volume GUID.
bool writeLimit(const SystemDisk& disk, DWORD mb) {
    HKEY key;
    if (!mb || !disk.key[0] || RegCreateKeyExW(HKEY_CURRENT_USER, disk.key, 0, nullptr, 0,
            KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr)) return false;
    DWORD old = 0;
    bool hadLimit = readNumber(key, L"MaxCapacity", old);
    bool ok = writeNumber(key, L"MaxCapacity", mb);
    if (ok && !writeNumber(key, L"NukeOnDelete", 0)) {
        if (hadLimit) writeNumber(key, L"MaxCapacity", old);
        else RegDeleteValueW(key, L"MaxCapacity");
        ok = false;
    }
    RegCloseKey(key);
    return ok && currentLimit(disk) == mb;
}

void notifyExplorer() {
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
        reinterpret_cast<LPARAM>(L"ShellState"), SMTO_ABORTIFHUNG, 500, nullptr);
}

bool systemConfirmation() {
    SHELLSTATE state{};
    SHGetSetSettings(&state, SSF_NOCONFIRMRECYCLE, FALSE);
    return !state.fNoConfirmRecycle;
}

bool setConfirmation(bool enabled) {
    SHELLSTATE state{};
    state.fNoConfirmRecycle = !enabled;
    SHGetSetSettings(&state, SSF_NOCONFIRMRECYCLE, TRUE);
    return systemConfirmation() == enabled;
}
