#pragma once

#include <windows.h>
#include <commctrl.h>
#include <iterator>

namespace toolbar {
constexpr COLORREF Surface = RGB(20, 22, 29);
constexpr COLORREF Border = RGB(49, 51, 62);
constexpr COLORREF Accent = RGB(255, 153, 72);

struct Button {
    UINT command;
    LPCWSTR label;
    LPCWSTR hint;
    int width;
    HWND handle = nullptr;
};

inline int Scale(int value, UINT dpi) { return MulDiv(value, dpi, 96); }

inline bool HighContrast() {
    HIGHCONTRASTW state{sizeof(state)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(state), &state, 0) &&
           (state.dwFlags & HCF_HIGHCONTRASTON);
}

inline void DarkCaption(HWND window) {
    HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dwm) return;
    using SetAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const auto set = reinterpret_cast<SetAttribute>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (set) {
        const BOOL dark = !HighContrast();
        if (FAILED(set(window, 20, &dark, sizeof(dark)))) set(window, 19, &dark, sizeof(dark));
        const COLORREF caption = dark ? Surface : 0xFFFFFFFF;
        set(window, 35, &caption, sizeof(caption));
    }
    FreeLibrary(dwm);
}

inline void Fill(HDC dc, const RECT& rect, COLORREF color) {
    const HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

inline LRESULT CALLBACK ButtonProc(HWND button, UINT message, WPARAM key, LPARAM data, UINT_PTR, DWORD_PTR) {
    const HWND parent = GetParent(button);
    switch (message) {
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, button, 0};
        TrackMouseEvent(&track);
        InvalidateRect(button, nullptr, FALSE);
        break;
    }
    case WM_MOUSELEAVE:
        InvalidateRect(button, nullptr, FALSE);
        break;
    case WM_KEYDOWN:
        if (key == VK_RETURN) { SendMessageW(button, BM_CLICK, 0, 0); return 0; }
        if (key == VK_TAB || key == VK_F5 || key == VK_F6 || key == VK_F11 || key == VK_ESCAPE) {
            SendMessageW(parent, message, key, data);
            return 0;
        }
        break;
    }
    return DefSubclassProc(button, message, key, data);
}

inline void Create(HWND parent, HINSTANCE instance, Button* first, Button* last) {
    HWND tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                               parent, nullptr, instance, nullptr);
    for (auto* action = first; action != last; ++action) {
        action->handle = CreateWindowExW(0, L"BUTTON", action->label, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 0, 0, parent,
                                         reinterpret_cast<HMENU>(static_cast<UINT_PTR>(action->command)), instance, nullptr);
        if (!action->handle) continue;
        SetWindowSubclass(action->handle, ButtonProc, 1, 0);
        TOOLINFOW tip{sizeof(tip), TTF_IDISHWND | TTF_SUBCLASS, parent, reinterpret_cast<UINT_PTR>(action->handle)};
        tip.lpszText = const_cast<LPWSTR>(action->hint);
        if (tips) SendMessageW(tips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip));
    }
}

inline void Draw(const DRAWITEMSTRUCT& item, HFONT font, UINT dpi, bool emphasized) {
    RECT rect = item.rcItem;
    POINT cursor{};
    const bool hover = GetCursorPos(&cursor) && ScreenToClient(item.hwndItem, &cursor) && PtInRect(&rect, cursor);
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const bool focused = (item.itemState & ODS_FOCUS) != 0;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool contrast = HighContrast();
    const bool highlight = (hover || pressed) && !disabled;
    Fill(item.hDC, rect, contrast ? GetSysColor(COLOR_BTNFACE) : Surface);
    const COLORREF face = contrast ? GetSysColor(highlight ? COLOR_HIGHLIGHT : COLOR_BTNFACE)
        : pressed ? RGB(50, 50, 64) : highlight ? RGB(39, 40, 52) : RGB(29, 30, 40);
    const COLORREF outline = contrast ? GetSysColor(COLOR_BTNTEXT) : focused ? Accent : Border;
    const auto fill = CreateSolidBrush(face);
    const auto pen = CreatePen(PS_SOLID, focused ? Scale(2, dpi) : 1, outline);
    const auto oldBrush = SelectObject(item.hDC, fill);
    const auto oldPen = SelectObject(item.hDC, pen);
    RoundRect(item.hDC, rect.left, rect.top, rect.right, rect.bottom, Scale(10, dpi), Scale(10, dpi));
    SelectObject(item.hDC, oldBrush);
    SelectObject(item.hDC, oldPen);
    DeleteObject(fill);
    DeleteObject(pen);
    const auto oldFont = SelectObject(item.hDC, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, contrast ? GetSysColor(disabled ? COLOR_GRAYTEXT : highlight ? COLOR_HIGHLIGHTTEXT : COLOR_BTNTEXT)
        : disabled ? RGB(141, 145, 160) : emphasized ? Accent : RGB(235, 236, 245));
    wchar_t label[64]{};
    GetWindowTextW(item.hwndItem, label, static_cast<int>(std::size(label)));
    InflateRect(&rect, -Scale(5, dpi), 0);
    DrawTextW(item.hDC, label, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(item.hDC, oldFont);
}
}
