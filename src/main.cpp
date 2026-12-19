#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <strsafe.h>
#include "level.h"
#include "recycle.h"
#include "visibility.h"
#include "startup.h"
#include "flyout.h"

namespace {
constexpr UINT trayEvent = WM_APP + 1;
const UINT explorerStarted = RegisterWindowMessageW(L"TaskbarCreated");
wchar_t root[32768];
unsigned long long capacity;
NOTIFYICONDATAW tray{};
bool installed;
int previous = -1;
bool busy;
bool modernTray;
bool customUI;
constexpr UINT reopenMenu = WM_APP + 2;

bool lightTheme() {
    DWORD value = 0, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
}

wchar_t file[32768];
bool confirmDelete = true;
bool hideEmpty = false;
bool autoStart = false;
const wchar_t* startupKey = startup::runKey;
wchar_t executable[32768];
UINT fullPercent = 5;

unsigned long long systemThreshold() {
    SystemDisk disk = systemDisk();
    DWORD mb = currentLimit(disk);
    if (!mb) mb = disk.megabytes(fullPercent);
    return mb * MiB;
}

bool saveSetting(HWND window, const wchar_t* name, UINT value) {
    wchar_t text[16];
    StringCchPrintfW(text, ARRAYSIZE(text), L"%u", value);
    if (WritePrivateProfileStringW(L"MiniBin", name, text, file)) return true;
    MessageBoxW(window, L"Не удалось сохранить MiniBin.ini. Проверьте права записи.",
                L"MiniBin", MB_ICONERROR);
    return false;
}

void applyStartup(HWND window, bool fromMenu = false) {
    bool requested = fromMenu ? !autoStart :
        GetPrivateProfileIntW(L"MiniBin", L"AutoStart", 1, file) == 1;
    if (!startup::configure(startupKey, executable, requested)) {
        MessageBoxW(window, L"Не удалось изменить автозапуск. Проверьте длину пути и права доступа.",
                    L"MiniBin", MB_ICONERROR);
        return;
    }
    if (fromMenu && !saveSetting(window, L"AutoStart", requested)) {
        if (startup::configure(startupKey, executable, autoStart)) return;
    }
    autoStart = requested;
}

void changeLimit(HWND window, const SystemDisk& disk, UINT percent) {
    DWORD mb = disk.megabytes(percent);
    if (!mb || !disk.key[0]) {
        MessageBoxW(window, L"Не удалось определить параметры системного тома.",
                    L"MiniBin", MB_ICONERROR);
        return;
    }
    wchar_t question[384];
    StringCchPrintfW(question, ARRAYSIZE(question),
        L"Задать размер корзины Windows на системном диске %u%% (%lu МБ)?\n\n"
        L"Будет включено перемещение файлов в корзину. При уменьшении лимита "
        L"Windows может удалить старые объекты без возможности восстановления.", percent, mb);
    if (MessageBoxW(window, question, L"Лимит заполнения", MB_YESNO | MB_ICONWARNING |
                    MB_DEFBUTTON2) != IDYES) return;
    if (!writeLimit(disk, mb)) {
        MessageBoxW(window, L"Не удалось применить лимит. Проверьте свойства корзины Windows.",
                    L"MiniBin", MB_ICONERROR);
        return;
    }
    fullPercent = percent;
    capacity = mb * MiB;
    saveSetting(window, L"FullPercent", percent);
    notifyExplorer();
}

void changeConfirmation(HWND window) {
    bool enabled = !confirmDelete;
    if (!enabled && MessageBoxW(window,
            L"Отключить подтверждение удаления в MiniBin и Проводнике Windows для всех дисков?",
            L"MiniBin", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    if (!setConfirmation(enabled)) {
        MessageBoxW(window, L"Windows не подтвердила изменение настроек удаления.",
                    L"MiniBin", MB_ICONERROR);
        return;
    }
    confirmDelete = enabled;
    saveSetting(window, L"ConfirmDelete", enabled);
    notifyExplorer();
}

// A shared installation ships a read-only template. Each user gets an
// independent writable copy, even when the chosen install folder is writable.
bool configPath(bool initialize) {
    wchar_t defaults[32768];
    StringCchPrintfW(defaults, ARRAYSIZE(defaults), L"%s\\MiniBin.defaults.ini", root);
    if (GetFileAttributesW(defaults) == INVALID_FILE_ATTRIBUTES) {
        return SUCCEEDED(StringCchPrintfW(file, ARRAYSIZE(file), L"%s\\MiniBin.ini", root));
    }
    wchar_t local[MAX_PATH], dir[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local)) ||
        FAILED(StringCchPrintfW(dir, ARRAYSIZE(dir), L"%s\\MiniBin", local)) ||
        FAILED(StringCchPrintfW(file, ARRAYSIZE(file), L"%s\\MiniBin.ini", dir))) return false;
    if (!initialize) return true;
    if (!CreateDirectoryW(dir, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    return CopyFileW(defaults, file, TRUE) || GetLastError() == ERROR_FILE_EXISTS;
}

void readConfig() {
    flyout::backgroundAlpha = flyout::opacity(GetPrivateProfileIntW(L"MiniBin", L"Transparency", 22, file));
    flyout::preferAcrylic = GetPrivateProfileIntW(L"MiniBin", L"UseAcrylic", 0, file) == 1;
    wchar_t flag[16];
    GetPrivateProfileStringW(L"MiniBin", L"ConfirmDelete", L"1", flag, ARRAYSIZE(flag), file);
    confirmDelete = wcscmp(flag, L"0") != 0;
    hideEmpty = GetPrivateProfileIntW(L"MiniBin", L"HideEmpty", 0, file) == 1;
    fullPercent = GetPrivateProfileIntW(L"MiniBin", L"FullPercent", 5, file);
    bool valid = false;
    for (UINT n : limits) if (n == fullPercent) valid = true;
    if (!valid) fullPercent = 5;
    capacity = systemThreshold();
}

bool toggle(const wchar_t* key, bool& value) {
    if (!WritePrivateProfileStringW(L"MiniBin", key, value ? L"0" : L"1", file))
        return false;
    value = !value;
    return true;
}

void desktopIcons(HWND window) {
    wchar_t system[MAX_PATH], program[MAX_PATH];
    UINT length = GetSystemDirectoryW(system, ARRAYSIZE(system));
    if (length && length < ARRAYSIZE(system) &&
        SUCCEEDED(StringCchPrintfW(program, ARRAYSIZE(program), L"%s\\rundll32.exe", system)) &&
        (INT_PTR)ShellExecuteW(window, L"open", program,
            L"shell32.dll,Control_RunDLL desk.cpl,,0", system, SW_SHOWNORMAL) > 32)
        return;
    MessageBoxW(window, L"Не удалось открыть параметры значков рабочего стола.",
                L"MiniBin", MB_ICONERROR);
}

void formatSize(wchar_t (&out)[32], unsigned long long bytes) {
    if (bytes < 1024) {
        StringCchPrintfW(out, ARRAYSIZE(out), L"%llu Байт", bytes);
        return;
    }
    const wchar_t* unit = L"КБайт";
    int shift = 10;
    if (bytes >= (1ULL << 50)) { unit = L"ПБайт"; shift = 50; }
    else if (bytes >= (1ULL << 30)) { unit = L"ГБайт"; shift = 30; }
    else if (bytes >= (1ULL << 20)) { unit = L"МБайт"; shift = 20; }
    StringCchPrintfW(out, ARRAYSIZE(out), L"%.2f %s", double(bytes) / (1ULL << shift), unit);
    if (wchar_t* dot = wcschr(out, L'.')) *dot = L',';
}

HICON load(bool light, int percent) {
    wchar_t path[32768];
    StringCchPrintfW(path, ARRAYSIZE(path), L"%s\\icons\\%s\\%03d.ico",
                     root, light ? L"light" : L"dark", percent);
    return (HICON)LoadImageW(nullptr, path, IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                            GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE);
}

void update() {
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    bool ok = SUCCEEDED(SHQueryRecycleBinW(nullptr, &info));
    if (hideEmpty && ok && info.i64NumItems == 0 && info.i64Size == 0) {
        if (tray.hWnd) flyout::dismiss(tray.hWnd);
        if (installed) Shell_NotifyIconW(NIM_DELETE, &tray);
        installed = false;
        return;
    }
    bool light = lightTheme();
    if (!capacity) capacity = systemThreshold();
    int percent = ok ? level(info.i64NumItems, info.i64Size, capacity ? capacity : ~0ULL) : 0;
    int key = percent + (light ? 200 : 0);
    wchar_t tip[128];
    if (ok) {
        wchar_t used[32], limit[32];
        formatSize(used, info.i64Size);
        formatSize(limit, capacity);
        StringCchPrintfW(tip, ARRAYSIZE(tip), L"Корзина • Объектов: %lld\n%s из %s",
                         info.i64NumItems, used, capacity ? limit : L"неизвестного объёма");
    } else {
        StringCchCopyW(tip, ARRAYSIZE(tip), L"Корзина недоступна");
    }
    if (installed && key == previous && !wcscmp(tip, tray.szTip)) return;
    HICON icon = load(light, percent);
    if (!icon) StringCchCatW(tip, ARRAYSIZE(tip), L"\nНе удалось загрузить ICO");
    tray.hIcon = icon ? icon : LoadIconW(nullptr, IDI_WARNING);
    StringCchCopyW(tray.szTip, ARRAYSIZE(tray.szTip), tip);
    bool adding = !installed;
    installed = Shell_NotifyIconW(adding ? NIM_ADD : NIM_MODIFY, &tray);
    if (adding && installed && tray.hWnd) {
        tray.uVersion = NOTIFYICON_VERSION_4;
        modernTray = Shell_NotifyIconW(NIM_SETVERSION, &tray);
        visibility::request(tray.hWnd, file);
    }
    if (flyout::tip.hwnd) flyout::tooltip(tray.hWnd, tip, light);
    previous = icon ? key : -1;
    if (icon) DestroyIcon(icon);
    tray.hIcon = nullptr;
}

void openBin(HWND window) {
    PIDLIST_ABSOLUTE pidl = nullptr;
    HRESULT result = SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &pidl);
    SHELLEXECUTEINFOW exec{};
    exec.cbSize = sizeof(exec);
    exec.fMask = SEE_MASK_IDLIST;
    exec.hwnd = window;
    exec.lpIDList = pidl;
    exec.nShow = SW_SHOWNORMAL;
    if (FAILED(result) || !ShellExecuteExW(&exec))
        MessageBoxW(window, L"Не удалось открыть корзину.", L"MiniBin", MB_ICONERROR);
    CoTaskMemFree(pidl);
}

void menu(HWND window) {
    POINT pt{};
    GetCursorPos(&pt);
    HMENU popup = CreatePopupMenu();
    if (!popup) return;
    AppendMenuW(popup, MF_STRING, 1, L"Открыть корзину");
    AppendMenuW(popup, MF_STRING, 2, confirmDelete ? L"Очистить корзину…" : L"Очистить корзину");
    AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
    HMENU settings = CreatePopupMenu();
    if (!settings) {
        DestroyMenu(popup);
        return;
    }
    AppendMenuW(settings, MF_STRING | (confirmDelete ? MF_CHECKED : MF_UNCHECKED),
                5, L"Подтверждать удаление");
    AppendMenuW(settings, MF_STRING | (hideEmpty ? MF_CHECKED : MF_UNCHECKED),
                6, L"Скрыть пустую корзину");
    AppendMenuW(settings, MF_STRING | (autoStart ? MF_CHECKED : MF_UNCHECKED),
                9, L"Автозапуск");
    SystemDisk disk = systemDisk();
    DWORD active = currentLimit(disk);
    HMENU choices = CreatePopupMenu();
    if (choices) {
        for (UINT i = 0; i < ARRAYSIZE(limits); ++i) {
            wchar_t label[64];
            StringCchPrintfW(label, ARRAYSIZE(label), L"%u%% системного диска", limits[i]);
            AppendMenuW(choices, MF_STRING, firstLimit + i, label);
        }
        for (UINT i = 0; i < ARRAYSIZE(limits); ++i)
            if (active && active == disk.megabytes(limits[i]))
                CheckMenuRadioItem(choices, 0, ARRAYSIZE(limits)-1, i, MF_BYPOSITION);
        AppendMenuW(settings, MF_POPUP, (UINT_PTR)choices, L"Лимит заполнения");
    }
    AppendMenuW(settings, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(settings, MF_STRING, 7, L"Значок на рабочем столе");
    AppendMenuW(settings, MF_STRING, 8, L"Значки панели задач");
    AppendMenuW(settings, MF_STRING, 3, L"Обновить");
    AppendMenuW(popup, MF_POPUP, (UINT_PTR)settings, L"Настройки");
    AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(popup, MF_STRING, 4, L"Выход");
    SetMenuDefaultItem(popup, 1, FALSE);
    SetForegroundWindow(window);
    int action = customUI ? flyout::track(window, popup, pt, lightTheme()) :
                           TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                pt.x, pt.y, 0, window, nullptr);
    DestroyMenu(popup);
    PostMessageW(window, WM_NULL, 0, 0);
    if (action >= int(firstLimit) && action < int(firstLimit + ARRAYSIZE(limits))) {
        changeLimit(window, disk, limits[action - firstLimit]);
        update();
        return;
    }
    switch (action) {
    case 1: openBin(window); break;
    case 2:
        if (!confirmDelete || MessageBoxW(window, L"Безвозвратно удалить содержимое корзины на всех дисках?",
                        L"MiniBin", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
            HRESULT hr = SHEmptyRecycleBinW(window, nullptr, SHERB_NOCONFIRMATION);
            if (FAILED(hr))
                MessageBoxW(window, L"Не удалось очистить корзину.", L"MiniBin", MB_ICONERROR);
            update();
        }
        break;
    case 5: changeConfirmation(window); break;
    case 6:
        if (!toggle(L"HideEmpty", hideEmpty))
            MessageBoxW(window, L"Не удалось сохранить MiniBin.ini. Настройка не изменена.",
                        L"MiniBin", MB_ICONERROR);
        else update();
        break;
    case 8:
        if ((INT_PTR)ShellExecuteW(window, L"open", L"ms-settings:taskbar",
                                   nullptr, nullptr, SW_SHOWNORMAL) <= 32)
            MessageBoxW(window, L"Не удалось открыть параметры панели задач.", L"MiniBin", MB_ICONERROR);
        break;
    case 7: desktopIcons(window); break;
    case 9: applyStartup(window, true); break;
    case 3: readConfig(); applyStartup(window); previous = -1; update(); break;
    case 4: DestroyWindow(window); break;
    }
}

LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_DESTROY) {
        flyout::dismiss(window);
        KillTimer(window, 1);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
    if (!tray.hWnd) return DefWindowProcW(window, msg, w, l);
    if (explorerStarted && msg == explorerStarted) {
        flyout::dismiss(window);
        installed = false;
        update();
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        if (w == visibility::retryTimer) {
            KillTimer(window, w);
            if (installed) visibility::request(window, file);
        } else if (w == flyout::showTip) {
            KillTimer(window, w);
            if (!busy && installed) flyout::tooltip(window, tray.szTip, lightTheme());
        } else if (w == flyout::checkTip) {
            POINT pt{};
            RECT rect{};
            NOTIFYICONIDENTIFIER id{};
            id.cbSize = sizeof(id);
            id.hWnd = window;
            id.uID = tray.uID;
            GetCursorPos(&pt);
            if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect)) && !PtInRect(&rect,pt))
                flyout::dismiss(window);
        } else if (w == 1) update();
        return 0;
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
        flyout::dismiss(window);
        tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP |
                      (customUI && flyout::custom() ? 0 : NIF_SHOWTIP);
        previous = -1;
        update();
        return 0;
    case reopenMenu:
    case trayEvent: {
        UINT event = msg == reopenMenu ? WM_CONTEXTMENU : LOWORD(l);
        if (busy || (msg == trayEvent && (modernTray ? HIWORD(l) : w) != tray.uID)) return 0;
        if (event == NIN_POPUPOPEN && customUI && !(tray.uFlags & NIF_SHOWTIP)) {
            SetTimer(window, flyout::showTip, 180, nullptr);
        } else if (event == NIN_POPUPCLOSE) {
            flyout::dismiss(window);
        } else if (event == WM_LBUTTONDBLCLK || event == NIN_KEYSELECT ||
                   event == WM_CONTEXTMENU || (!modernTray && event == WM_RBUTTONUP)) {
            busy = true;
            flyout::dismiss(window);
            if (event == WM_LBUTTONDBLCLK || event == NIN_KEYSELECT) openBin(window);
            else menu(window);
            busy = false;
        }
        return 0;
    }
    }
    return DefWindowProcW(window, msg, w, l);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    DWORD length = GetModuleFileNameW(nullptr, root, ARRAYSIZE(root));
    if (!length || length >= ARRAYSIZE(root) - 48) return 1;
    StringCchCopyW(executable, ARRAYSIZE(executable), root);
    wchar_t* slash = wcsrchr(root, L'\\');
    if (!slash) return 1;
    *slash = 0;
    SetProcessDPIAware();
    const bool check = !wcscmp(args, L"--check");
    if (!configPath(!check)) {
        if (!check) MessageBoxW(nullptr, L"Не удалось создать файл настроек MiniBin.ini.",
                                L"MiniBin", MB_ICONERROR);
        return 8;
    }
    readConfig();
    if (check) {
        if (!capacity) return 7;
        for (int n = 0; n <= 100; n += 25)
            for (int t = 0; t < 2; ++t) {
                HICON icon = load(t != 0, n);
                if (!icon) return 2;
                DestroyIcon(icon);
            }
        return 0;
    }
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\MiniBin.Tray.8597341");
    if (!lock) return 3;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND first = FindWindowW(L"MiniBin.TrayWindow", nullptr);
        if (first) {
            DWORD pid = 0;
            GetWindowThreadProcessId(first, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(first, reopenMenu, 0, 0);
        }
        CloseHandle(lock);
        return 0;
    }
    if (FAILED(OleInitialize(nullptr))) return 4;
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpszClassName = L"MiniBin.TrayWindow";
    cls.lpfnWndProc = procedure;
    if (!RegisterClassW(&cls)) return 5;
    HWND window = CreateWindowW(cls.lpszClassName, L"MiniBin", WS_POPUP,
                                0,0,0,0,nullptr,nullptr,instance,nullptr);
    if (!window || !SetTimer(window, 1, 3000, nullptr)) return 6;
    applyStartup(window);
    customUI = flyout::init();
    tray.cbSize = sizeof(tray);
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | (customUI && flyout::custom() ? 0 : NIF_SHOWTIP);
    tray.uCallbackMessage = trayEvent;
    update();
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    OleUninitialize();
    CloseHandle(lock);
    return 0;
}
