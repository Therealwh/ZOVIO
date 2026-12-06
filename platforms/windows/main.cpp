#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {
constexpr wchar_t Site[] = L"https://telegram-news.top/";
constexpr wchar_t WindowClass[] = L"ZovioDesktopWindow";
constexpr UINT Back = 101, Refresh = 102, Home = 103, Exit = 104, Forward = 105, Fullscreen = 106;
HWND window;
ComPtr<ICoreWebView2Controller> controller;
ComPtr<ICoreWebView2> web;
WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
LONG_PTR windowStyle;
HMENU windowMenu;
bool fullscreen;

std::wstring_view HttpsAuthority(std::wstring_view uri) {
    if (!uri.starts_with(L"https://") || uri.find_first_of(L"\\\r\n\t ") != uri.npos) return {};
    uri.remove_prefix(8);
    return uri.substr(0, uri.find_first_of(L"/?#"));
}

bool IsSite(std::wstring_view uri) {
    const auto host = HttpsAuthority(uri);
    return host == L"telegram-news.top" || host == L"telegram-news.top:443";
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
    if (!controller) return;
    RECT bounds{};
    GetClientRect(window, &bounds);
    controller->put_Bounds(bounds);
}

void SetFullscreen(bool enabled) {
    if (enabled == fullscreen) return;
    fullscreen = enabled;
    if (enabled) {
        GetWindowPlacement(window, &placement);
        windowStyle = GetWindowLongPtrW(window, GWL_STYLE);
        windowMenu = GetMenu(window);
        SetMenu(window, nullptr);
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& area = monitor.rcMonitor;
        SetWindowLongPtrW(window, GWL_STYLE, windowStyle & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(window, nullptr, area.left, area.top, area.right - area.left, area.bottom - area.top,
                     SWP_NOZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, windowStyle);
        SetMenu(window, windowMenu);
        SetWindowPlacement(window, &placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    Resize();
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
        settings->put_IsWebMessageEnabled(FALSE);
    }

    EventRegistrationToken token{};
    // Относится к переходам самого окна: вложенные кадры плееров и рекламы не затрагивает.
    web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            LPWSTR uri = nullptr;
            if (FAILED(args->get_Uri(&uri)) || !uri || !IsSite(uri)) args->put_Cancel(TRUE);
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
                else if (IsShareLink(uri)) ShellExecuteW(window, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL);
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
            BOOL success = FALSE;
            COREWEBVIEW2_WEB_ERROR_STATUS status{};
            args->get_IsSuccess(&success);
            args->get_WebErrorStatus(&status);
            if (!success && status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) {
                SetWindowTextW(window, L"ZOVIO | Не удалось загрузить страницу. Нажмите F5 для повтора");
            }
            return S_OK;
        }).Get(), &token);
    web->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
        [](ICoreWebView2* sender, IUnknown*) -> HRESULT {
            BOOL containsFullscreen = FALSE;
            if (SUCCEEDED(sender->get_ContainsFullScreenElement(&containsFullscreen))) SetFullscreen(containsFullscreen != FALSE);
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
                PostMessageW(window, WM_COMMAND, Fullscreen, 0);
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
    controller->put_IsVisible(TRUE);
    web->Navigate(Site);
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
    case WM_SIZE: Resize(); return 0;
    case WM_MOVE:
        if (controller) controller->NotifyParentWindowPositionChanged();
        return 0;
    case WM_SETFOCUS:
        if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_F5 && web) { web->Reload(); return 0; }
        if (wparam == VK_F11) { SetFullscreen(!fullscreen); return 0; }
        break;
    case WM_XBUTTONDOWN:
        Navigate(GET_XBUTTON_WPARAM(wparam) != XBUTTON1);
        return TRUE;
    case WM_CLOSE:
        SaveWindowPlacement();
        break;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case Back: Navigate(false); return 0;
        case Forward: Navigate(true); return 0;
        case Refresh: if (web) web->Reload(); return 0;
        case Home: if (web) web->Navigate(Site); return 0;
        case Fullscreen: SetFullscreen(!fullscreen); return 0;
        // Выход идёт через WM_CLOSE, чтобы размер и состояние окна сохранились.
        case Exit: PostMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
        }
        break;
    case WM_DESTROY:
        if (fullscreen && windowMenu) DestroyMenu(windowMenu);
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
    UINT dpi = 96;
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        using SetDpiContext = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        const auto set = reinterpret_cast<SetDpiContext>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        using SystemDpi = UINT(WINAPI*)();
        const auto systemDpi = reinterpret_cast<SystemDpi>(GetProcAddress(user32, "GetDpiForSystem"));
        if (set) set(reinterpret_cast<DPI_AWARENESS_CONTEXT>(-4));
        if (systemDpi) dpi = systemDpi();
    }
    WNDCLASSW type{};
    type.lpfnWndProc = WindowProc;
    type.hInstance = instance;
    type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    type.lpszClassName = WindowClass;
    RegisterClassW(&type);

    HMENU menu = CreateMenu();
    AppendMenuW(menu, MF_STRING, Back, L"Назад");
    AppendMenuW(menu, MF_STRING, Forward, L"Вперёд");
    AppendMenuW(menu, MF_STRING, Home, L"Главная");
    AppendMenuW(menu, MF_STRING, Refresh, L"Обновить (F5)");
    AppendMenuW(menu, MF_STRING, Fullscreen, L"Полный экран (F11)");
    AppendMenuW(menu, MF_STRING, Exit, L"Выход");
    window = CreateWindowExW(0, WindowClass, L"ZOVIO", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1180, dpi, 96), MulDiv(800, dpi, 96),
                             nullptr, menu, instance, nullptr);
    if (!window) {
        DestroyMenu(menu);
        CoUninitialize();
        return 1;
    }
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
