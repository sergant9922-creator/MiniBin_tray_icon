#pragma once
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

namespace flyout {
constexpr wchar_t className[] = L"MiniBin.Flyout";
constexpr UINT showTip = 2, checkTip = 3;
bool custom() {
    HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW), 0, nullptr};
    BOOL reader = FALSE;
    SystemParametersInfoW(SPI_GETSCREENREADER, 0, &reader, 0);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    return !reader && !(contrast.dwFlags & HCF_HIGHCONTRASTON);
}

bool transparencyEnabled() {
    DWORD enabled = 1, bytes = sizeof(enabled);
    LONG result = RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &enabled, &bytes);
    return result == ERROR_FILE_NOT_FOUND || (result == ERROR_SUCCESS && enabled);
}

constexpr BYTE opacity(UINT transparency) {
    return BYTE(((100 - (transparency <= 50 ? transparency : 22)) * 255 + 50) / 100);
}
BYTE backgroundAlpha = opacity(22);
bool preferAcrylic = false;

// UpdateLayeredWindow expects premultiplied BGRA. Only the neutral surface
// and the hover fill are translucent. Keep glyphs and separators opaque.
constexpr DWORD surfacePixel(DWORD pixel, DWORD background, BYTE alpha) {
    pixel &= 0xffffff;
    if (pixel == 0xff00ff) return 0; // outside the rounded rectangle
    if (pixel != background) return pixel | 0xff000000;
    DWORD gray = ((background & 255) * alpha + 127) / 255;
    return (DWORD(alpha) << 24) | (gray * 0x010101);
}

// Rasterize the shapes before blending. A partial glyph covers only some
// samples, so its edge carries exactly the uncovered fraction of the surface.
inline int sampleScale(UINT dpi) {
    return dpi <= 144 ? 4 : 2;
}

inline void scaleDC(HDC dc, int scale) {
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 1, 1, nullptr);
    SetViewportExtEx(dc, scale, scale, nullptr);
}

inline DWORD resolvePixel(const DWORD* src, int stride, int scale,
                          DWORD bg, DWORD hover, BYTE alpha) {
    unsigned a = 0, r = 0, g = 0, b = 0;
    const BYTE hoverAlpha = alpha + (255-alpha)/3;
    for (int y = 0; y < scale; ++y) {
        for (int x = 0; x < scale; ++x) {
            DWORD color = src[y*stride+x] & 0xffffff;
            DWORD sample = color == hover ? surfacePixel(color, hover, hoverAlpha)
                                          : surfacePixel(color, bg, alpha);
            a += sample >> 24;
            r += (sample >> 16) & 255;
            g += (sample >> 8) & 255;
            b += sample & 255;
        }
    }
    const unsigned n = scale * scale;
    auto mean = [n](unsigned v) { return (v + n/2) / n; };
    return (mean(a)<<24) | (mean(r)<<16) | (mean(g)<<8) | mean(b);
}

struct Panel {
    HWND hwnd = nullptr;
    HMENU menu = nullptr; // null for the tooltip
    UINT dpi = 96;
    int selected = -1;
    RECT work{};
    wchar_t text[128]{};
    bool light = true;
    bool acrylic = false, layered = false;

    void backdrop() {
        acrylic = false;
        layered = false;
        if (backgroundAlpha == 255 || !transparencyEnabled()) return;
        const BOOL dark = !light;
        const int transient = 3; // DWMSBT_TRANSIENTWINDOW, Windows 11 22H2+
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        const MARGINS full{-1,-1,-1,-1};
        OSVERSIONINFOEXW os{};
        os.dwOSVersionInfoSize = sizeof(os);
        os.dwBuildNumber = 22621;
        DWORDLONG mask = VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL);
        if (preferAcrylic && VerifyVersionInfoW(&os, VER_BUILDNUMBER, mask) &&
            SUCCEEDED(DwmSetWindowAttribute(hwnd, 38, &transient, sizeof(transient))) &&
            SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd, &full))) {
            acrylic = true;
            return;
        }
        // Use explicit alpha even when DWM reports an opaque acrylic surface.
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
        layered = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) != 0;
    }
    int px(int value) const { return MulDiv(value, dpi, 96); }
    int count() const { return GetMenuItemCount(menu); }
    bool separator(int i) const {
        // GetMenuState packs the submenu count into the same bits as MF_SEPARATOR.
        MENUITEMINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = MIIM_FTYPE;
        return GetMenuItemInfoW(menu, i, TRUE, &info) && (info.fType & MFT_SEPARATOR);
    }
    int top(int n) const {
        int y = px(4);
        for (int i = 0; i < n; ++i) y += px(separator(i) ? 9 : 34);
        return y;
    }
    int hit(int y) const {
        for (int i = 0; i < count(); ++i)
            if (y >= top(i) && y < top(i+1) && !separator(i)) return i;
        return -1;
    }
    void select(int i) {
        if (selected == i) return;
        selected = i;
        if (layered) redraw();
        else InvalidateRect(hwnd, nullptr, FALSE);
    }
    HFONT font(int size, int weight = FW_NORMAL) const {
        return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           0, 0, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    }
    static void box(HDC dc, RECT r, COLORREF fill, COLORREF stroke, int radius) {
        HBRUSH brush = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, 1, stroke);
        auto b = SelectObject(dc, brush);
        auto p = SelectObject(dc, pen);
        RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
        SelectObject(dc, b);
        SelectObject(dc, p);
        DeleteObject(brush);
        DeleteObject(pen);
    }
    void redraw() {
        HDC dc = GetDC(nullptr);
        paint(dc);
        ReleaseDC(nullptr, dc);
    }
    void paint(HDC target) {
        RECT r;
        GetClientRect(hwnd, &r);
        HDC dc = CreateCompatibleDC(target);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        const int scale = sampleScale(dpi);
        const int stride = r.right * scale;
        info.bmiHeader.biWidth = stride;
        info.bmiHeader.biHeight = -r.bottom * scale;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(target, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) {
            DeleteDC(dc);
            return;
        }
        auto old = SelectObject(dc, bitmap);
        scaleDC(dc, scale);
        COLORREF bg = light ? RGB(249,249,249) : RGB(44,44,44);
        COLORREF fg = light ? RGB(26,26,26) : RGB(250,250,250);
        COLORREF edge = light ? RGB(216,216,216) : RGB(75,75,75);
        COLORREF hover = light ? RGB(235,235,235) : RGB(62,62,62);
        COLORREF accent = light ? RGB(0,95,170) : RGB(96,205,255);
        SetDCBrushColor(dc, layered ? RGB(255,0,255) : bg);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        box(dc, r, bg, edge, px(menu ? 16 : 9));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, fg);
        HFONT normal = font(menu ? 14 : 13);
        auto previous = SelectObject(dc, normal);
        if (!menu) {
            RECT label{px(12), px(8), r.right-px(10), r.bottom};
            DrawTextW(dc, text, -1, &label, DT_NOPREFIX | DT_WORDBREAK);
        } else {
            HFONT symbols = CreateFontW(-px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, 0, 0, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe Fluent Icons");
            SelectObject(dc, symbols);
            wchar_t name[LF_FACESIZE]{};
            GetTextFaceW(dc, ARRAYSIZE(name), name);
            bool fluent = !lstrcmpiW(name, L"Segoe Fluent Icons");
            SelectObject(dc, normal);
            for (int i = 0; i < count(); ++i) {
                RECT row{px(4), top(i), r.right-px(4), top(i+1)};
                int mid = (row.top+row.bottom)/2;
                if (separator(i)) {
                    RECT line{px(12),mid,r.right-px(12),mid+1};
                    SetDCBrushColor(dc, edge);
                    FillRect(dc, &line, (HBRUSH)GetStockObject(DC_BRUSH));
                    continue;
                }
                if (i == selected) box(dc, row, hover, hover, px(8));
                wchar_t title[128]{};
                GetMenuStringW(menu, i, title, ARRAYSIZE(title), MF_BYPOSITION);
                row.left = px(37);
                DrawTextW(dc, title, -1, &row, DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                bool sub = GetSubMenu(menu, i) != nullptr;
                bool checked = GetMenuState(menu, i, MF_BYPOSITION) & MF_CHECKED;
                int id = GetMenuItemID(menu, i);
                if (fluent) {
                    auto glyph = [&](wchar_t ch, int x) {
                        RECT dest{x-px(12),row.top,x+px(12),row.bottom};
                        DrawTextW(dc, &ch, 1, &dest, DT_SINGLELINE|DT_CENTER|DT_VCENTER);
                    };
                    SelectObject(dc, symbols);
                    if (checked) {
                        SetTextColor(dc, accent);
                        glyph(0xe73e,px(20));
                        SetTextColor(dc, fg);
                    } else {
                        switch (id) {
                        case 1: glyph(0xe8a7,px(20)); break;
                        case 2: glyph(0xe74d,px(20)); break;
                        case 3: glyph(0xe72c,px(20)); break;
                        case 4: glyph(0xe711,px(20)); break;
                        case 7: glyph(0xe7f4,px(20)); break;
                        case 8: glyph(0xe7c4,px(20)); break;
                        }
                    }
                    if (sub) {
                        glyph(GetMenuItemID(GetSubMenu(menu,i),0) == 5 ? 0xe713 : 0xe9d9, px(20));
                        glyph(0xe974, r.right-px(19));
                    }
                    SelectObject(dc, normal);
                    continue;
                }
                int x = px(20);
                auto pen = CreatePen(PS_SOLID, px(2), checked ? accent : fg);
                auto was = SelectObject(dc, pen);
                auto line = [&](int a, int b, int c, int d) {
                    MoveToEx(dc, x+px(a),mid+px(b),nullptr);
                    LineTo(dc, x+px(c),mid+px(d));
                };
                if (checked) {
                    line(-5,0,-2,3); line(-2,3,5,-4);
                } else if (id == 1) {
                    line(-6,-3,-6,5); line(-6,5,5,5); line(5,5,5,0);
                    line(-2,1,6,-6); line(0,-6,6,-6); line(6,-6,6,-1);
                } else if (id == 2) {
                    line(-6,-4,7,-4); line(-2,-6,3,-6);
                    line(-4,-2,-3,6); line(-3,6,3,6); line(3,6,4,-2);
                } else if (id == 4) {
                    line(-4,-4,5,5); line(-4,4,5,-5);
                }
                if (sub) {
                    x = r.right-px(19);
                    line(-2,-4,2,0); line(2,0,-2,4);
                }
                SelectObject(dc, was);
                DeleteObject(pen);
            }
            DeleteObject(symbols);
        }
        SelectObject(dc, previous);
        DeleteObject(normal);
        GdiFlush();
        SetMapMode(dc, MM_TEXT);
        auto pixels = static_cast<DWORD*>(bits);
        BYTE alpha = acrylic ? (menu ? 92 : 156) : (layered ? backgroundAlpha : 255);
        // Resolve into the top-left of the same bitmap, preserving its stride.
        for (int y = 0; y < r.bottom; ++y) {
            for (int x = 0; x < r.right; ++x) {
                const DWORD* src = pixels + (y * stride + x) * scale;
                pixels[y*stride+x] = resolvePixel(src, stride, scale, bg, hover, alpha);
            }
        }
        if (layered) {
            POINT origin{};
            SIZE size{r.right, r.bottom};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (!UpdateLayeredWindow(hwnd, nullptr, nullptr, &size, dc, &origin, 0, &blend, ULW_ALPHA)) {
                layered = false;
                SetLayeredWindowAttributes(hwnd, 0, backgroundAlpha, LWA_ALPHA);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        } else {
            BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        }
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    bool open(HWND owner, POINT anchor, bool isLight, HMENU model, const RECT* parent = nullptr, bool left = false) {
        light = isLight;
        menu = model;
        selected = -1;
        HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        work = mi.rcWork;
        UINT dy = 96;
        if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dpi, &dy))) dpi = 96;
        int width = px(210), height = 0;
        HDC dc = GetDC(nullptr);
        int saved = SaveDC(dc);
        scaleDC(dc, sampleScale(dpi));
        HFONT f = font(menu ? 14 : 13);
        auto old = SelectObject(dc, f);
        if (menu) {
            height = top(count())+px(4);
            for (int i=0; i<count(); ++i) {
                wchar_t title[128]{};
                int len = GetMenuStringW(menu, i, title, ARRAYSIZE(title), MF_BYPOSITION);
                SIZE size{};
                GetTextExtentPoint32W(dc, title, len, &size);
                if (width < size.cx+px(76)) width = size.cx+px(76);
            }
        } else {
            RECT bounds{0,0,px(360),0};
            DrawTextW(dc, text, -1, &bounds, DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
            width = bounds.right+px(24);
            height = bounds.bottom+px(16);
        }
        SelectObject(dc, old);
        DeleteObject(f);
        RestoreDC(dc, saved);
        ReleaseDC(nullptr, dc);
        int x = anchor.x-(menu ? 0 : width/2);
        int y = anchor.y - height - px(10);
        if (parent) {
            x = parent->right;
            if ((left && parent->left - width >= work.left) || x + width > work.right) x = parent->left - width;
            y = anchor.y-px(4);
        } else if (y < work.top) y = anchor.y + px(12);
        if (x+width > work.right) x = work.right-width;
        if (x < work.left) x = work.left;
        if (y+height > work.bottom) y = work.bottom-height;
        if (y < work.top) y = work.top;
        hwnd = CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|((menu && !parent) ? 0 : WS_EX_NOACTIVATE),
            className, L"MiniBin", WS_POPUP, x,y,width,height,owner,nullptr,GetModuleHandleW(nullptr),this);
        if (!hwnd) return false;
        backdrop();
        int corners = menu ? 2 : 3;
        if (!layered && FAILED(DwmSetWindowAttribute(hwnd, 33, &corners, sizeof(corners)))) {
            int radius = px(menu ? 16 : 9);
            HRGN region = CreateRoundRectRgn(0,0,width+1,height+1,radius,radius);
            if (!SetWindowRgn(hwnd, region, FALSE)) DeleteObject(region);
        }
        if (layered) redraw();
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
        return true;
    }
    void close() {
        if (hwnd) DestroyWindow(hwnd);
        hwnd = nullptr;
    }
};

inline LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        auto dc = BeginPaint(window,&ps);
        auto panel = reinterpret_cast<Panel*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (panel && !panel->layered) panel->paint(dc);
        EndPaint(window,&ps);
        return 0;
    }
    return DefWindowProcW(window,msg,w,l);
}

bool init() {
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = procedure;
    cls.lpszClassName = className;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.style = CS_DROPSHADOW;
    return RegisterClassW(&cls) != 0;
}

Panel tip;
void dismiss(HWND owner) {
    KillTimer(owner, showTip);
    KillTimer(owner, checkTip);
    tip.close();
}

void tooltip(HWND owner, const wchar_t* text, bool light) {
    POINT pt{};
    GetCursorPos(&pt);
    tip.close();
    StringCchCopyW(tip.text, ARRAYSIZE(tip.text), text);
    if (tip.open(owner, pt, light, nullptr)) SetTimer(owner, checkTip, 160, nullptr);
}

// HMENU remains the command model and the accessible fallback.
int track(HWND owner, HMENU model, POINT anchor, bool light) {
    Panel panels[3];
    if (!custom() || !panels[0].open(owner,anchor,light,model))
        return TrackPopupMenu(model, TPM_RETURNCMD|TPM_RIGHTBUTTON,
                              anchor.x,anchor.y,0,owner,nullptr);
    int depth = 0, action = 0;
    RECT initial;
    GetWindowRect(panels[0].hwnd, &initial);
    bool left = initial.left - panels[0].work.left > panels[0].work.right - initial.right;
    auto collapse = [&](int to) {
        while (depth > to) panels[depth--].close();
    };
    auto expand = [&](bool keyboard) {
        Panel& p = panels[depth];
        if (p.selected < 0 || depth >= 2) return;
        HMENU sub = GetSubMenu(p.menu,p.selected);
        if (!sub) return;
        RECT rect;
        GetWindowRect(p.hwnd,&rect);
        POINT pt{rect.left,rect.top+p.top(p.selected)};
        if (panels[depth+1].open(owner,pt,light,sub,&rect,left)) {
            ++depth;
            RECT child;
            GetWindowRect(panels[depth].hwnd,&child);
            left = child.left < rect.left;
            if (keyboard) panels[depth].select(0);
        }
    };
    HWND capture = panels[0].hwnd;
    SetForegroundWindow(capture);
    SetFocus(capture);
    SetCapture(capture);
    MSG msg{};
    int down = -1;
    while (GetCapture() == capture) {
        int result = GetMessageW(&msg,nullptr,0,0);
        if (result <= 0) {
            if (!result) PostQuitMessage((int)msg.wParam);
            break;
        }
        if (msg.message == WM_CANCELMODE || msg.message == WM_SYSKEYDOWN ||
            (msg.message == WM_ACTIVATEAPP && !msg.wParam)) break;
        if (msg.message == WM_KEYDOWN) {
            Panel& p = panels[depth];
            if (msg.wParam == VK_ESCAPE || msg.wParam == VK_LEFT) {
                if (!depth) break;
                collapse(depth-1);
            } else if (msg.wParam == VK_UP || msg.wParam == VK_DOWN) {
                int i = p.selected, delta = msg.wParam == VK_UP ? -1 : 1;
                if (i < 0 && delta < 0) i = 0;
                do { i = (i+delta+p.count()) % p.count(); } while (p.separator(i));
                p.select(i);
            } else if (msg.wParam == VK_RIGHT || msg.wParam == VK_RETURN || msg.wParam == VK_SPACE) {
                if (p.selected < 0) continue;
                if (GetSubMenu(p.menu, p.selected)) expand(true);
                else if (msg.wParam != VK_RIGHT) {
                    action = GetMenuItemID(p.menu, p.selected);
                    break;
                }
            }
            continue;
        }
        if (msg.message == WM_MOUSEMOVE || msg.message == WM_LBUTTONDOWN ||
            msg.message == WM_RBUTTONDOWN || msg.message == WM_LBUTTONUP ||
            msg.message == WM_RBUTTONUP) {
            int n = depth;
            RECT rect{};
            for (; n >= 0; --n) {
                GetWindowRect(panels[n].hwnd,&rect);
                if (PtInRect(&rect,msg.pt)) break;
            }
            if (n < 0) {
                if (msg.message != WM_MOUSEMOVE) break;
                continue;
            }
            Panel& p = panels[n];
            int i = p.hit(msg.pt.y-rect.top);
            if (i < 0) {
                down = -1;
                continue;
            }
            if (p.selected != i) {
                down = -1;
                collapse(n);
                p.select(i);
            }
            if (GetSubMenu(p.menu,i)) {
                if (depth == n) expand(false);
                down = -1;
            } else if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN) {
                down = GetMenuItemID(p.menu,i);
            } else if (msg.message != WM_MOUSEMOVE && down == (int)GetMenuItemID(p.menu,i)) {
                action = down;
                break;
            }
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (GetCapture() == capture) ReleaseCapture();
    collapse(-1);
    return action;
}
}
