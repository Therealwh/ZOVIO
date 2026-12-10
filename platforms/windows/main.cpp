#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include "toolbar.h"
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {
constexpr wchar_t Site[] = L"https://telegram-news.top/";
constexpr wchar_t WindowClass[] = L"ZovioDesktopWindow";
constexpr UINT Back = 101, Refresh = 102, Home = 103, Exit = 104, Forward = 105, Fullscreen = 106;
constexpr UINT_PTR VideoLeaseTimer = 1;
constexpr UINT VideoLeaseDurationMs = 8000;
HWND window;
ComPtr<ICoreWebView2Controller> controller;
ComPtr<ICoreWebView2> web;
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
LONG_PTR windowStyle;
bool fullscreen, windowFullscreen, playerFullscreen;
std::optional<UINT64> navigationId;
bool videoDocumentReady, closing;
ULONGLONG videoLeaseExpires;
constexpr UINT Update = 107, LeaveFullscreen = 108, FocusToolbar = 109;
#define ZOVIO_VERSION L"0.1.3"
constexpr wchar_t StartupPage[] = L"https://telegram-news.top/?zovio_platform=windows&zovio_version=" ZOVIO_VERSION;
constexpr wchar_t UpdatePage[] = L"https://telegram-news.top/install?platform=windows&version=" ZOVIO_VERSION;
#undef ZOVIO_VERSION
UINT windowDpi = 96;
HFONT toolbarFont;
toolbar::Button actions[] = {
    {Back, L"‹  Назад", L"Назад (Alt+←)", 82},
    {Forward, L"Вперёд  ›", L"Вперёд (Alt+→)", 92},
    {Home, L"Главная", L"На главную", 86},
    {Refresh, L"Обновить", L"Обновить страницу (F5)", 98},
    {Fullscreen, L"Полный экран", L"Полный экран (F11). Выход по Esc", 122},
    {Update, L"Проверить обновления", L"Проверить обновления ZOVIO", 175},
};

int Scale(int value) { return toolbar::Scale(value, windowDpi); }
int ToolbarHeight() { return fullscreen ? 0 : Scale(48); }

void UpdateToolbarFont() {
    if (toolbarFont) DeleteObject(toolbarFont);
    toolbarFont = CreateFontW(-Scale(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"Segoe UI");
}

void FocusPage() {
    if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void FocusNextButton(HWND previous, bool reverse) {
    const int count = static_cast<int>(std::size(actions));
    int index = reverse ? count : -1;
    for (int i = 0; i < count; ++i) if (actions[i].handle && actions[i].handle == previous) index = i;
    for (int i = index + (reverse ? -1 : 1); i >= 0 && i < count; i += reverse ? -1 : 1) {
        const auto button = actions[i].handle;
        if (IsWindowVisible(button) && IsWindowEnabled(button)) { SetFocus(button); return; }
    }
    FocusPage();
}

std::wstring_view HttpsAuthority(std::wstring_view uri) {
    if (!uri.starts_with(L"https://") || uri.find_first_of(L"\\\r\n\t ") != uri.npos) return {};
    uri.remove_prefix(8);
    return uri.substr(0, uri.find_first_of(L"/?#"));
}

bool IsSite(std::wstring_view uri) {
    const auto host = HttpsAuthority(uri);
    return host == L"telegram-news.top" || host == L"telegram-news.top:443";
}

void ClearVideoLease() {
    if (!videoLeaseExpires) return;
    videoLeaseExpires = 0;
    KillTimer(window, VideoLeaseTimer);
    SetThreadExecutionState(ES_CONTINUOUS);
}

void RenewVideoLease() {
    if (GetForegroundWindow() != window || !IsWindowVisible(window) || IsIconic(window)) {
        ClearVideoLease();
        return;
    }
    const auto expires = GetTickCount64() + VideoLeaseDurationMs;
    if (!SetTimer(window, VideoLeaseTimer, VideoLeaseDurationMs, nullptr)) return;
    if (!videoLeaseExpires && !SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED)) {
        KillTimer(window, VideoLeaseTimer);
        return;
    }
    videoLeaseExpires = expires;
}

void ReceiveVideoMessage(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) {
    if (!videoDocumentReady || closing) return;

    // The slash in Site terminates the authority exactly as WebView2 serializes it.
    LPWSTR source = nullptr, current = nullptr;
    const bool fromCurrentSite = SUCCEEDED(args->get_Source(&source)) && source &&
        std::wstring_view(source).starts_with(Site) && SUCCEEDED(sender->get_Source(&current)) &&
        current && std::wstring_view(source) == current;
    CoTaskMemFree(current);
    CoTaskMemFree(source);
    if (!fromCurrentSite) return;

    LPWSTR message = nullptr;
    if (SUCCEEDED(args->get_WebMessageAsJson(&message)) && message) {
        const std::wstring_view json(message);
        if (json == L"\"zovio:video:tick\"") RenewVideoLease();
        else if (json == L"\"zovio:video:stop\"") ClearVideoLease();
    }
    CoTaskMemFree(message);
}

void SetWebViewVisible(bool visible) {
    if (!visible) ClearVideoLease();
    if (controller) controller->put_IsVisible(visible);
}

bool IsReleaseLink(std::wstring_view uri) {
    constexpr std::wstring_view project = L"https://github.com/Therealwh/ZOVIO/releases";
    if (!uri.starts_with(project)) return false;
    uri.remove_prefix(project.size());
    if (uri.empty() || uri == L"/latest") return true;
    constexpr std::wstring_view download = L"/download/v";
    constexpr std::wstring_view package = L"/ZOVIO.exe";
    if (!uri.starts_with(download) || !uri.ends_with(package)) return false;
    uri.remove_prefix(download.size());
    uri.remove_suffix(package.size());
    for (int part = 0; part < 3; ++part) {
        const auto dot = uri.find(L'.');
        if ((part == 2) != (dot == uri.npos)) return false;
        const auto number = uri.substr(0, dot);
        if (number.empty() || number.size() > 9 || number.find_first_not_of(L"0123456789") != number.npos) return false;
        if (part < 2) uri.remove_prefix(dot + 1);
    }
    return true;
}

bool IsShareLink(std::wstring_view uri) {
    const auto host = HttpsAuthority(uri);
    return host == L"vk.com" || host == L"t.me" || host == L"api.whatsapp.com" ||
           host == L"twitter.com" || host == L"www.liveinternet.ru";
}

// Профиль, кеш и настройки приложения. Переменная ZOVIO_DATA_DIR задаёт другой каталог
// (нужна для проверки второй копии, не затрагивая рабочую).
std::filesystem::path AppData() {
    wchar_t custom[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"ZOVIO_DATA_DIR", custom, 32768);
    if (length > 0 && length < 32768) return std::filesystem::path(custom);
    PWSTR local = nullptr;
    std::filesystem::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        result = std::filesystem::path(local) / L"ZOVIO";
        CoTaskMemFree(local);
    }
    return result;
}

// Размер и состояние окна сохраняются между запусками в %LOCALAPPDATA%\ZOVIO\window.ini.
void SaveWindowPlacement() {
    const std::filesystem::path settings = AppData() / L"window.ini";
    WINDOWPLACEMENT current{sizeof(WINDOWPLACEMENT)};
    if (fullscreen) current = placement;
    else if (!GetWindowPlacement(window, &current)) return;
    if (current.showCmd == SW_SHOWMINIMIZED) current.showCmd = SW_SHOWNORMAL;
    std::error_code error;
    std::filesystem::create_directories(AppData(), error);
    wchar_t value[64]{};
    swprintf_s(value, L"%ld %ld %ld %ld %u", current.rcNormalPosition.left, current.rcNormalPosition.top,
               current.rcNormalPosition.right, current.rcNormalPosition.bottom, current.showCmd);
    WritePrivateProfileStringW(L"window", L"placement", value, settings.c_str());
}

bool RestoreWindowPlacement() {
    const std::filesystem::path settings = AppData() / L"window.ini";
    wchar_t value[64]{};
    if (!GetPrivateProfileStringW(L"window", L"placement", L"", value, 64, settings.c_str())) return false;
    long left = 0, top = 0, right = 0, bottom = 0;
    unsigned int show = SW_SHOWNORMAL;
    if (swscanf_s(value, L"%ld %ld %ld %ld %u", &left, &top, &right, &bottom, &show) != 5) return false;
    const RECT area{left, top, right, bottom};
    MONITORINFO monitor{sizeof(MONITORINFO)};
    // Окно возвращается на место только если оно целиком помещается на подключённом экране.
    if (right - left < 640 || bottom - top < 400 ||
        !GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONULL), &monitor)) return false;
    WINDOWPLACEMENT restored{sizeof(WINDOWPLACEMENT)};
    restored.showCmd = show == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    restored.rcNormalPosition = area;
    SetWindowPlacement(window, &restored);
    return true;
}

void Resize() {
    RECT bounds{};
    GetClientRect(window, &bounds);
    int left = Scale(12);
    for (const auto& action : actions) {
        if (!action.handle) continue;
        if (fullscreen) ShowWindow(action.handle, SW_HIDE);
        else {
            const int width = Scale(action.width);
            SetWindowPos(action.handle, nullptr, left, Scale(7), width, Scale(34), SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            left += width + Scale(6);
        }
    }
    const int height = ToolbarHeight();
    bounds.top = height;
    if (bounds.bottom < bounds.top) bounds.bottom = bounds.top;
    if (controller) controller->put_Bounds(bounds);
    const RECT bar{0, 0, bounds.right, Scale(48)};
    InvalidateRect(window, &bar, FALSE);
}

void SetFullscreen(bool enabled) {
    if (enabled == fullscreen) return;
    fullscreen = enabled;
    if (enabled) {
        GetWindowPlacement(window, &placement);
        windowStyle = GetWindowLongPtrW(window, GWL_STYLE);
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& area = monitor.rcMonitor;
        SetWindowLongPtrW(window, GWL_STYLE, windowStyle & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top,
                     SWP_NOZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, windowStyle);
        SetWindowPlacement(window, &placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    Resize();
}

void ToggleWindowFullscreen() {
    if (playerFullscreen) return;
    windowFullscreen = !windowFullscreen;
    SetFullscreen(windowFullscreen);
    if (windowFullscreen) FocusPage();
}

void ExitWindowFullscreen() {
    windowFullscreen = false;
    if (playerFullscreen && web) {
        // Родительский документ может закрыть полный экран, открытый плеером во вложенном кадре.
        web->ExecuteScript(L"if (document.fullscreenElement) document.exitFullscreen().catch(() => {});", nullptr);
    }
    SetFullscreen(playerFullscreen);
}

void UpdateNavigation() {
    BOOL back = FALSE, forward = FALSE;
    if (web) {
        web->get_CanGoBack(&back);
        web->get_CanGoForward(&forward);
    }
    EnableWindow(actions[0].handle, back);
    EnableWindow(actions[1].handle, forward);
}

void Navigate(bool forward) {
    if (!web) return;
    BOOL available = FALSE;
    if (forward) web->get_CanGoForward(&available);
    else web->get_CanGoBack(&available);
    if (available) forward ? web->GoForward() : web->GoBack();
}

void SetUpWebView() {
    ComPtr<ICoreWebView2Settings> settings;
    web->get_Settings(&settings);
    if (settings) {
        settings->put_AreHostObjectsAllowed(FALSE);
        settings->put_IsWebMessageEnabled(TRUE);
    }

    ComPtr<ICoreWebView2Controller2> colors;
    if (SUCCEEDED(controller.As(&colors))) colors->put_DefaultBackgroundColor({255, 11, 12, 16});

    EventRegistrationToken token{};
    web->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>(
        [](ICoreWebView2*, IUnknown*) -> HRESULT { UpdateNavigation(); return S_OK; }).Get(), &token);
    web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            ReceiveVideoMessage(sender, args);
            return S_OK;
        }).Get(), &token);
    web->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
            if (FAILED(args->get_ProcessFailedKind(&kind)) ||
                kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
                kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE) {
                ClearVideoLease();
                videoDocumentReady = false;
                navigationId.reset();
            } else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_FRAME_RENDER_PROCESS_EXITED) {
                ClearVideoLease();
            }
            return S_OK;
        }).Get(), &token);
    // Относится к переходам самого окна: вложенные кадры плееров и рекламы не затрагивает.
    web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            ClearVideoLease();
            LPWSTR uri = nullptr;
            if (SUCCEEDED(args->get_Uri(&uri)) && uri && IsSite(uri)) {
                videoDocumentReady = false;
                navigationId.reset();
                UINT64 id;
                if (SUCCEEDED(args->get_NavigationId(&id))) navigationId = id;
            } else {
                args->put_Cancel(TRUE);
                BOOL gesture = FALSE, redirected = FALSE;
                if (uri && IsReleaseLink(uri) && SUCCEEDED(args->get_IsUserInitiated(&gesture)) && gesture &&
                    SUCCEEDED(args->get_IsRedirected(&redirected)) && !redirected) {
                    ShellExecuteW(window, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(), &token);
    web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [](ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            args->put_Handled(TRUE);
            BOOL gesture = FALSE;
            LPWSTR uri = nullptr;
            args->get_IsUserInitiated(&gesture);
            args->get_Uri(&uri);
            if (gesture && uri) {
                if (IsSite(uri)) sender->Navigate(uri);
                else if (IsShareLink(uri) || IsReleaseLink(uri)) ShellExecuteW(window, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
            }
            CoTaskMemFree(uri);
            return S_OK;
        }).Get(), &token);
    web->add_DocumentTitleChanged(Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
        [](ICoreWebView2* sender, IUnknown*) -> HRESULT {
            LPWSTR title = nullptr;
            if (SUCCEEDED(sender->get_DocumentTitle(&title)) && title && *title) {
                SetWindowTextW(window, (std::wstring(L"ZOVIO | ") + title).c_str());
            }
            CoTaskMemFree(title);
            return S_OK;
        }).Get(), &token);
    web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
            UINT64 id;
            if (FAILED(args->get_NavigationId(&id)) || navigationId != id) return S_OK;
            navigationId.reset();

            BOOL success = FALSE;
            COREWEBVIEW2_WEB_ERROR_STATUS status{};
            args->get_IsSuccess(&success);
            args->get_WebErrorStatus(&status);
            videoDocumentReady = success != FALSE;
            if (!success) {
                ClearVideoLease();
                if (status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) {
                    SetWindowTextW(window, L"ZOVIO | Не удалось загрузить страницу. Нажмите F5 для повтора");
                }
            }
            return S_OK;
        }).Get(), &token);
    web->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
        [](ICoreWebView2* sender, IUnknown*) -> HRESULT {
            BOOL containsFullscreen = FALSE;
            if (SUCCEEDED(sender->get_ContainsFullScreenElement(&containsFullscreen))) {
                playerFullscreen = containsFullscreen != FALSE;
                SetFullscreen(windowFullscreen || playerFullscreen);
            }
            return S_OK;
        }).Get(), &token);
    controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
        [](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
            COREWEBVIEW2_KEY_EVENT_KIND event{};
            UINT key = 0;
            args->get_KeyEventKind(&event);
            args->get_VirtualKey(&key);
            const bool down = event == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN;
            if (down && key == VK_F5) {
                args->put_Handled(TRUE);
                PostMessageW(window, WM_COMMAND, Refresh, 0);
            } else if (down && key == VK_F11) {
                args->put_Handled(TRUE);
                COREWEBVIEW2_PHYSICAL_KEY_STATUS physical{};
                if (SUCCEEDED(args->get_PhysicalKeyStatus(&physical)) && !physical.WasKeyDown) {
                    PostMessageW(window, WM_COMMAND, Fullscreen, 0);
                }
            } else if (down && key == VK_ESCAPE && fullscreen) {
                args->put_Handled(TRUE);
                PostMessageW(window, WM_COMMAND, LeaveFullscreen, 0);
            } else if (down && key == VK_F6 && !fullscreen) {
                args->put_Handled(TRUE);
                PostMessageW(window, WM_COMMAND, FocusToolbar, 0);
            } else if (event == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN && !fullscreen) {
                // Alt+стрелки работают как в браузере; в полноэкранном режиме клавиши уходят плееру.
                if (key == VK_LEFT) {
                    args->put_Handled(TRUE);
                    PostMessageW(window, WM_COMMAND, Back, 0);
                } else if (key == VK_RIGHT) {
                    args->put_Handled(TRUE);
                    PostMessageW(window, WM_COMMAND, Forward, 0);
                }
            }
            return S_OK;
        }).Get(), &token);

    Resize();
    SetWebViewVisible(IsWindowVisible(window) && !IsIconic(window));
    web->Navigate(StartupPage);
}

void ShowStartupError() {
    MessageBoxW(window, L"Не удалось запустить Microsoft Edge WebView2. Установите или восстановите WebView2 Runtime.",
                L"ZOVIO", MB_OK | MB_ICONERROR);
    if (window) PostMessageW(window, WM_CLOSE, 0, 0);
}

void StartWebView() {
    const std::filesystem::path profile = AppData() / L"WebView2";
    // Дополнительные параметры браузера берутся из WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS
    // (нужна для автоматических проверок). Объект параметров — из SDK: он реализует
    // все версии интерфейса, которые спрашивает загрузчик.
    ComPtr<ICoreWebView2EnvironmentOptions> options;
    wchar_t extra[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", extra, 32768);
    if (length > 0 && length < 32768) {
        options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        if (options) options->put_AdditionalBrowserArguments(extra);
    }
    const auto result = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT error, ICoreWebView2Environment* environment) -> HRESULT {
                if (!window) return S_OK;
                if (FAILED(error) || !environment) { ShowStartupError(); return S_OK; }
                if (FAILED(environment->CreateCoreWebView2Controller(window,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT error, ICoreWebView2Controller* instance) -> HRESULT {
                            if (!window) return S_OK;
                            if (FAILED(error) || !instance) { ShowStartupError(); return S_OK; }
                            controller = instance;
                            if (FAILED(controller->get_CoreWebView2(&web)) || !web) ShowStartupError();
                            else SetUpWebView();
                            return S_OK;
                        }).Get()))) ShowStartupError();
                return S_OK;
            }).Get());
    if (FAILED(result)) ShowStartupError();
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_ACTIVATE:
        if (LOWORD(wparam) == WA_INACTIVE) ClearVideoLease();
        break;
    case WM_SIZE:
        if (window) {
            if (wparam == SIZE_MINIMIZED) SetWebViewVisible(false);
            else {
                Resize();
                SetWebViewVisible(IsWindowVisible(hwnd) && !IsIconic(hwnd));
            }
        }
        return 0;
    case WM_SHOWWINDOW:
        SetWebViewVisible(wparam && !IsIconic(hwnd));
        break;
    case WM_WINDOWPOSCHANGED: {
        const auto& position = *reinterpret_cast<WINDOWPOS*>(lparam);
        if (position.flags & SWP_HIDEWINDOW) SetWebViewVisible(false);
        else if (position.flags & SWP_SHOWWINDOW) SetWebViewVisible(!IsIconic(hwnd));
        break;
    }
    case WM_TIMER:
        if (wparam == VideoLeaseTimer) {
            if (videoLeaseExpires && GetTickCount64() >= videoLeaseExpires) ClearVideoLease();
            return 0;
        }
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lparam)->ptMinTrackSize = {Scale(730), Scale(420)};
        return 0;
    case WM_DPICHANGED: {
        windowDpi = HIWORD(wparam);
        UpdateToolbarFont();
        const RECT& area = *reinterpret_cast<RECT*>(lparam);
        if (!fullscreen) SetWindowPos(hwnd, nullptr, area.left, area.top, area.right - area.left,
                                      area.bottom - area.top, SWP_NOZORDER | SWP_NOACTIVATE);
        if (window) Resize();
        return 0;
    }
    case WM_SETTINGCHANGE:
        toolbar::DarkCaption(hwnd);
        RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        break;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lparam);
        if (item.CtlType == ODT_BUTTON) { toolbar::Draw(item, toolbarFont, windowDpi, item.CtlID == Update); return TRUE; }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(hwnd, &paint);
        RECT bar{};
        GetClientRect(hwnd, &bar);
        toolbar::Fill(dc, bar, RGB(11, 12, 16));
        bar.bottom = ToolbarHeight();
        if (bar.bottom > 0) {
            const bool contrast = toolbar::HighContrast();
            toolbar::Fill(dc, bar, contrast ? GetSysColor(COLOR_BTNFACE) : toolbar::Surface);
            bar.top = bar.bottom - 1;
            toolbar::Fill(dc, bar, contrast ? GetSysColor(COLOR_BTNTEXT) : toolbar::Border);
        }
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_MOVE:
        if (controller) controller->NotifyParentWindowPositionChanged();
        return 0;
    case WM_SETFOCUS:
        if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_F5 && web) { web->Reload(); return 0; }
        if (wparam == VK_F11) {
            if ((lparam & (1LL << 30)) == 0) ToggleWindowFullscreen();
            return 0;
        }
        if (wparam == VK_ESCAPE && fullscreen) { ExitWindowFullscreen(); return 0; }
        if (wparam == VK_F6 && !fullscreen) {
            bool onToolbar = false;
            for (const auto& action : actions) if (action.handle && GetFocus() == action.handle) onToolbar = true;
            if (onToolbar) FocusPage();
            else FocusNextButton(nullptr, false);
            return 0;
        }
        if (wparam == VK_TAB && !fullscreen) {
            FocusNextButton(GetFocus(), (GetKeyState(VK_SHIFT) & 0x8000) != 0);
            return 0;
        }
        break;
    case WM_XBUTTONDOWN:
        Navigate(GET_XBUTTON_WPARAM(wparam) != XBUTTON1);
        return TRUE;
    case WM_CLOSE:
        closing = true;
        ClearVideoLease();
        SaveWindowPlacement();
        break;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case Back: Navigate(false); return 0;
        case Forward: Navigate(true); return 0;
        case Refresh: if (web) web->Reload(); return 0;
        case Home: if (web) web->Navigate(Site); return 0;
        case Fullscreen: ToggleWindowFullscreen(); return 0;
        case LeaveFullscreen: ExitWindowFullscreen(); return 0;
        case FocusToolbar: FocusNextButton(nullptr, false); return 0;
        case Update: if (web) web->Navigate(UpdatePage); return 0;
        // Выход идёт через WM_CLOSE, чтобы размер и состояние окна сохранились.
        case Exit: PostMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
        }
        break;
    case WM_DESTROY:
        closing = true;
        ClearVideoLease();
        if (toolbarFont) DeleteObject(toolbarFont);
        if (controller) controller->Close();
        web.Reset();
        controller.Reset();
        window = nullptr;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    // Интерфейс остаётся чётким при масштабе экрана выше 100% (Windows 10 1703 и новее).

    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        using SetDpiContext = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        const auto set = reinterpret_cast<SetDpiContext>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        using SystemDpi = UINT(WINAPI*)();
        const auto systemDpi = reinterpret_cast<SystemDpi>(GetProcAddress(user32, "GetDpiForSystem"));
        if (set) set(reinterpret_cast<DPI_AWARENESS_CONTEXT>(-4));
        if (systemDpi) windowDpi = systemDpi();
    }
    WNDCLASSW type{};
    type.lpfnWndProc = WindowProc;
    type.hInstance = instance;
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    type.lpszClassName = WindowClass;
    RegisterClassW(&type);

    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&controls);
    window = CreateWindowExW(0, WindowClass, L"ZOVIO", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, Scale(1180), Scale(800),
                             nullptr, nullptr, instance, nullptr);
    if (!window) {
        CoUninitialize();
        return 1;
    }
    toolbar::DarkCaption(window);
    UpdateToolbarFont();
    toolbar::Create(window, instance, std::begin(actions), std::end(actions));
    UpdateNavigation();
    Resize();
    ShowWindow(window, RestoreWindowPlacement() ? SW_SHOW : show);
    StartWebView();
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    CoUninitialize();
    return static_cast<int>(message.wParam);
}
