#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cassert>
#include <cstdio>

int prompts, requests;
int answer = IDNO;
#define MessageBoxW(...) (++prompts, answer)
#include <strsafe.h>
#include "../src/level.h"
bool noConfirm;
void shellSettings(SHELLSTATE* state, DWORD mask, BOOL write) {
    assert(mask == SSF_NOCONFIRMRECYCLE);
    if (write) noConfirm = state->fNoConfirmRecycle;
    else state->fNoConfirmRecycle = noConfirm;
}
#define SHGetSetSettings shellSettings
#include "../src/recycle.h"
SystemDisk mockDisk;
#define systemDisk() mockDisk
#define notifyExplorer() ((void)0)
#define SHEmptyRecycleBinW(...) (++requests, E_FAIL)
int choice = 2;
int items = 0;
HRESULT status = S_OK;
DWORD lastAction;
#include "../src/flyout.h"
int selectItem(HMENU popup) {
    flyout::Panel panel{};
    panel.menu = popup;
    assert(panel.separator(2) && !panel.separator(3));
    HMENU settings = GetSubMenu(popup, 3);
    assert(settings && GetMenuItemCount(settings) == 8);
    assert(GetMenuItemID(settings, 0) == 5 && GetMenuItemID(settings, 1) == 6);
    assert(GetMenuItemID(settings, 5) == 7 && GetMenuItemID(settings, 6) == 8 && GetMenuItemID(settings, 7) == 3);
    assert(GetMenuItemID(settings, 2) == 9);
    HMENU choices = GetSubMenu(settings, 3);
    assert(choices && GetMenuItemCount(choices) == 6);
    for (int i = 0; i < 6; i++) {
        assert(GetMenuItemID(choices, i) == firstLimit + i);
        bool checked = GetMenuState(choices, i, MF_BYPOSITION) & MF_CHECKED;
        assert(checked == (currentLimit(mockDisk) == mockDisk.megabytes(limits[i])));
    }
    return choice;
}
#define TrackPopupMenu(popup,...) selectItem(popup)
#define SHQueryRecycleBinW(path,info) ((info)->i64NumItems = items, status)
#define Shell_NotifyIconW(action,data) (lastAction=(action), TRUE)
#include "../src/main.cpp"

void checkPromotion() {
    PWSTR dir = nullptr;
    assert(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DONT_VERIFY, nullptr, &dir)));
    wchar_t program[MAX_PATH];
    StringCchPrintfW(program, ARRAYSIZE(program), L"%s\\MiniBin.exe", dir);
    CoTaskMemFree(dir);
    assert(visibility::matches(L"{905e63b6-c1bf-494e-b29c-65b732d3d21a}\\MiniBin.exe", program));
    HKEY parent;
    DWORD disposition;
    assert(!RegCreateKeyExW(HKEY_CURRENT_USER, mockDisk.key, 0, nullptr, 0,
                            KEY_ALL_ACCESS, nullptr, &parent, &disposition));
    assert(disposition == REG_CREATED_NEW_KEY);
    auto add = [&](const wchar_t* id, const wchar_t* path, DWORD uid) {
        HKEY key;
        assert(!RegCreateKeyExW(parent, id, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr));
        assert(!RegSetValueExW(key, L"ExecutablePath", 0, REG_SZ, (const BYTE*)path,
                                (wcslen(path)+1)*sizeof(wchar_t)));
        assert(writeNumber(key, L"UID", uid));
        assert(writeNumber(key, L"IsPromoted", 0));
        RegCloseKey(key);
    };
    add(L"1",L"C:\\Other\\MiniBin.exe",1);
    add(L"2",L"C:\\Tray\\MiniBin.exe",2);
    assert(!visibility::promote(parent, L"C:\\Tray\\MiniBin.exe"));
    add(L"3",L"C:\\Tray\\MiniBin.exe",1);
    assert(visibility::promote(parent, L"C:\\TRAY\\MiniBin.exe"));
    for (wchar_t id[] = L"1"; *id <= L'3'; ++*id) {
        DWORD n = 0, length = sizeof(n);
        assert(!RegGetValueW(parent,id,L"IsPromoted",RRF_RT_REG_DWORD,nullptr,&n,&length));
        assert(n == DWORD(*id == L'3'));
        assert(!RegDeleteKeyW(parent, id));
    }
    RegCloseKey(parent);
    assert(!RegDeleteKeyW(HKEY_CURRENT_USER,mockDisk.key));
}

int main() {
    static_assert(flyout::opacity(22) == 199 && flyout::opacity(0) == 255);
    static_assert(flyout::opacity(50) == 128 && flyout::opacity(101) == 199);
    static_assert(flyout::surfacePixel(0xff00ff, 0x2c2c2c, 199) == 0);
    static_assert(flyout::surfacePixel(0xf9f9f9, 0xf9f9f9, 199) == 0xc7c2c2c2);
    static_assert(flyout::surfacePixel(0x191919, 0xf9f9f9, 92) == 0xff191919);
    static_assert(flyout::surfacePixel(0xf9f9f9, 0xf9f9f9, 92) == 0x5c5a5a5a);
    static_assert(flyout::surfacePixel(0x2c2c2c, 0x2c2c2c, 156) == 0x9c1b1b1b);
    // Half-covered edges blend premultiplied text and background, including alpha.
    const DWORD lightEdge[] = {0xf9f9f9, 0x1a1a1a, 0xf9f9f9, 0x1a1a1a};
    assert(flyout::resolvePixel(lightEdge,2,2,0xf9f9f9,0xebebeb,199) == 0xe36e6e6e);
    const DWORD darkEdge[] = {0x2c2c2c, 0xfafafa, 0x2c2c2c, 0xfafafa};
    assert(flyout::resolvePixel(darkEdge,2,2,0x2c2c2c,0x3e3e3e,199) == 0xe38e8e8e);
    assert(flyout::resolvePixel(darkEdge,2,2,0x2c2c2c,0x3e3e3e,255) == 0xff939393);
    mockDisk.bytes = 500ULL << 30;
    StringCchPrintfW(mockDisk.key, ARRAYSIZE(mockDisk.key),
                     L"Software\\MiniBinTest-%lu-%lu", GetCurrentProcessId(), GetTickCount());
    checkPromotion();
    wchar_t temp[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp));
    assert(GetTempFileNameW(temp, L"mbt", 0, root));
    assert(DeleteFileW(root) && CreateDirectoryW(root, nullptr));
    assert(configPath(true));
    readConfig();
    assert(confirmDelete && fullPercent == 5 && capacity);
    startupKey = mockDisk.key; // Never modify the test user's real startup list.
    StringCchCopyW(executable, ARRAYSIZE(executable), L"C:\\Мои программы\\MiniBin.exe");
    applyStartup(nullptr);
    assert(autoStart);
    wchar_t command[MAX_PATH];
    DWORD size = sizeof(command);
    assert(!RegGetValueW(HKEY_CURRENT_USER, startupKey, startup::name,
                         RRF_RT_REG_SZ, nullptr, command, &size));
    assert(!wcscmp(command, L"\"C:\\Мои программы\\MiniBin.exe\""));
    choice = 9;
    menu(nullptr);
    assert(!autoStart && GetPrivateProfileIntW(L"MiniBin",L"AutoStart",1,file) == 0);
    applyStartup(nullptr);
    assert(!autoStart && RegGetValueW(HKEY_CURRENT_USER, startupKey, startup::name,
           RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_FILE_NOT_FOUND);
    menu(nullptr);
    assert(autoStart && GetPrivateProfileIntW(L"MiniBin",L"AutoStart",0,file) == 1);
    menu(nullptr);
    assert(!autoStart);
    choice = 2;
    auto five = capacity;
    menu(nullptr);
    assert(requests == 0 && prompts == 1);
    choice = 5;
    menu(nullptr);
    assert(confirmDelete && !noConfirm);
    answer = IDYES;
    menu(nullptr);
    assert(noConfirm);
    answer = IDNO;
    choice = 2;
    readConfig();
    assert(!confirmDelete);
    menu(nullptr);
    assert(requests == 1 && prompts == 4); // simulated error only
    choice = 5;
    menu(nullptr);
    choice = 2;
    assert(confirmDelete && !noConfirm && five == 25ULL * 1024 * MiB);
    choice = firstLimit;
    menu(nullptr); // cancel
    assert(!currentLimit(mockDisk));
    answer = IDYES;
    for (UINT i = 0; i < ARRAYSIZE(limits); ++i) {
        choice = firstLimit + i;
        menu(nullptr);
        readConfig();
        assert(fullPercent == limits[i]);
        assert(currentLimit(mockDisk) == limits[i] * 5120);
        assert(capacity == fullPercent * 5120 * MiB);
    }
    assert(RegDeleteKeyW(HKEY_CURRENT_USER, mockDisk.key) == ERROR_SUCCESS);
    assert(WritePrivateProfileStringW(L"MiniBin",L"FullPercent",L"100",file));
    readConfig();
    assert(capacity == five && !hideEmpty && installed);
    answer = IDNO;
    choice = 6;
    menu(nullptr);
    readConfig();
    assert(hideEmpty && !installed && lastAction == NIM_DELETE);
    items = 1; // zero-byte file
    update();
    assert(installed && lastAction == NIM_ADD);
    items = 0;
    update();
    assert(!installed);
    status = E_FAIL;
    update();
    assert(installed);
    status = S_OK;
    update();
    assert(!installed);
    menu(nullptr);
    readConfig();
    assert(!hideEmpty && installed && confirmDelete);
    assert(DeleteFileW(file) && RemoveDirectoryW(root));
    auto check = [](unsigned long long bytes, const wchar_t* expected) {
        wchar_t result[32];
        formatSize(result, bytes);
        assert(!wcscmp(expected, result));
    };
    check(0,L"0 Байт");
    check(1023,L"1023 Байт");
    check(1024,L"1,00 КБайт");
    check(1536,L"1,50 КБайт");
    check(1ULL<<20,L"1,00 МБайт");
    check(1ULL<<30,L"1,00 ГБайт");
    check(1ULL<<40,L"1024,00 ГБайт");
    check(1ULL<<50,L"1,00 ПБайт");
    puts("PASS");
}
