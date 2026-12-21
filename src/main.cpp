#include "common.hpp"
#include <commdlg.h>
#include "actions.hpp"
#include "iids.hpp"
#include <shlwapi.h>
ComPtr<ICoreWebView2Controller> controller;
ComPtr<ICoreWebView2> view;
void fatal(string text) {
    MessageBoxW(window, wide(text).c_str(), L"Tux Manager", MB_ICONERROR);
    PostQuitMessage(1);
}
template <class T, class F, class A, class B>
ComPtr<T> handlerImpl(F func, HRESULT (STDMETHODCALLTYPE T::*)(A, B)) {
    struct Callback final : T {
        F call;
        atomic<ULONG> references{1};
        explicit Callback(F fn) : call(move(fn)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
            if (!out)
                return E_POINTER;
            *out = nullptr;
            if (id != IID_IUnknown && id != interfaceId<T>())
                return E_NOINTERFACE;
            *out = static_cast<T*>(this);
            AddRef();
            return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
        ULONG STDMETHODCALLTYPE Release() override {
            auto n = --references;
            if (!n)
                delete this;
            return n;
        }
        HRESULT STDMETHODCALLTYPE Invoke(A a, B b) override {
            try {
                call(a, b);
            } catch (const exception& e) {
                fatal(e.what());
            }
            return S_OK;
        }
    };
    ComPtr<T> result;
    result.Attach(new Callback(move(func)));
    return result;
}
template <class T, class F> ComPtr<T> handler(F func) {
    return handlerImpl<T>(move(func), &T::Invoke);
}
void resize() {
    if (controller) {
        RECT rect;
        GetClientRect(window, &rect);
        controller->put_Bounds(rect);
    }
}
#ifdef TUX_SMOKE
#include "smoke.hpp"
#endif
LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_SIZE:
        resize();
        return 0;
    case WM_DPICHANGED: {
        auto r = (RECT*)lp;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto p = (MINMAXINFO*)lp;
        auto dpi = GetDpiForWindow(h);
        p->ptMinTrackSize = {MulDiv(830, dpi, 96), MulDiv(590, dpi, 96)};
        return 0;
    }
    case WM_SETFOCUS:
        if (controller)
            controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
    case incoming:
    case outgoing: {
        unique_ptr<J> msg(reinterpret_cast<J*>(lp));
        try {
            if (m == incoming) {
#ifdef TUX_SMOKE
                if (smokeCommand(*msg))
                    return 0;
#endif
                handle(*msg);
            } else if (view)
                view->PostWebMessageAsJson(wide(dump(*msg)).c_str());
        } catch (const exception& e) {
            fail(msg->value("action", ""), e.what());
        }
        return 0;
    }
    case WM_CLOSE:
        if (busy) {
            MessageBoxW(h,
                        localize(L"Дождитесь завершения операции или отмените загрузку.",
                                 L"Wait for the current operation to finish or cancel the download."),
                        L"Tux Manager", MB_ICONINFORMATION);
            return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
void webReady(HRESULT hr, ICoreWebView2Controller* c) {
    require(SUCCEEDED(hr) && c,
            localize("Не удалось создать контроллер WebView2", "Could not create the WebView2 controller"));
    controller = c;
    require(SUCCEEDED(c->get_CoreWebView2(&view)), localize("WebView2 недоступен", "WebView2 unavailable"));
    ComPtr<ICoreWebView2Settings> settings;
    view->get_Settings(&settings);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_AreDevToolsEnabled(FALSE);
    settings->put_AreHostObjectsAllowed(FALSE);
    settings->put_AreDefaultScriptDialogsEnabled(FALSE);
    settings->put_IsStatusBarEnabled(FALSE);
    settings->put_IsZoomControlEnabled(FALSE);
    EventRegistrationToken t;
    auto origin = make_shared<wstring>();
    auto nav = handler<ICoreWebView2NavigationStartingEventHandler>([origin](auto, auto args) {
        LPWSTR p = nullptr;
        args->get_Uri(&p);
        // Only NavigateToString, initiated once by this host, may load a document.
        if (origin->empty() && p &&
            (wstring_view(p).starts_with(L"data:text/html;") || wcscmp(p, L"about:blank") == 0))
            *origin = p;
        else
            args->put_Cancel(TRUE);
        CoTaskMemFree(p);
    });
    auto popup = handler<ICoreWebView2NewWindowRequestedEventHandler>(
        [](auto, auto args) { args->put_Handled(TRUE); });
    auto recv = handler<ICoreWebView2WebMessageReceivedEventHandler>([origin](auto, auto args) {
        LPWSTR source = nullptr;
        args->get_Source(&source);

        bool ok = source && !origin->empty() && (wcscmp(source, L"about:blank") == 0 || *origin == source);
        CoTaskMemFree(source);
        if (!ok)
            return;
        LPWSTR data = nullptr;
        if (FAILED(args->get_WebMessageAsJson(&data)) || !data)
            return;
        wstring str(data);
        CoTaskMemFree(data);
        if (str.size() > 256 * 1024)
            return;
        auto msg = J::parse(utf(str), nullptr, false);
        if (msg.is_object() && msg.contains("action") && msg.at("action").is_string())
            post(incoming, move(msg));
    });
    require(SUCCEEDED(view->add_NavigationStarting(nav.Get(), &t)) &&
                SUCCEEDED(view->add_NewWindowRequested(popup.Get(), &t)) &&
                SUCCEEDED(view->add_WebMessageReceived(recv.Get(), &t)),
            localize("Ошибка регистрации событий WebView2", "Could not register WebView2 events"));
    resize();
    controller->put_IsVisible(TRUE);
    auto html = resource(101);
#ifdef TUX_SMOKE
    html.insert(
        html.find("<script>"),
        R"(<script>window.onerror=(msg,url,line)=>chrome.webview.postMessage({action:'smoke',label:'error',msg,line});</script>)");
    html += "<script>" + resource(104) + "</script>";
#endif
    require(SUCCEEDED(view->NavigateToString(wide(html).c_str())),
            localize("Ошибка загрузки интерфейса", "Could not load the interface"));
}
void start() {
    PWSTR folder = nullptr;
    require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &folder)),
            localize("Нет каталога LocalAppData", "LocalAppData unavailable"));
    root = fs::path(folder) / L"TuxManager";
    CoTaskMemFree(folder);
#ifdef TUX_SMOKE
    root = exe.parent_path() / L"smoke-data";
#endif
    fs::create_directories(root);
    useEnglish = englishPreferred();
    Handle instance(CreateMutexW(nullptr, FALSE, L"Local\\TuxManager.Desktop.v1"));
#ifndef TUX_SMOKE
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (auto existing = FindWindowW(L"TuxManagerMain", nullptr)) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        return;
    }
#endif
    try {
        config = assistant::Config::load();
    } catch (...) {
        config = {};
    }
    HMODULE loader = LoadLibraryExW((exe.parent_path() / L"WebView2Loader.dll").c_str(), nullptr,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    require(loader != nullptr, localize("Положите WebView2Loader.dll рядом с Tux Manager.exe",
                                        "Place WebView2Loader.dll next to Tux Manager.exe"));
    auto create = reinterpret_cast<decltype(&CreateCoreWebView2EnvironmentWithOptions)>(
        GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions"));
    require(create != nullptr,
            localize("Не подходит версия WebView2Loader.dll", "Incompatible WebView2Loader.dll version"));
    WNDCLASSW cls{};
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpfnWndProc = procedure;
    cls.lpszClassName = L"TuxManagerMain";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hIcon = LoadIconW(cls.hInstance, MAKEINTRESOURCEW(1));
    cls.hbrBackground = CreateSolidBrush(RGB(16, 19, 25));
    check(RegisterClassW(&cls) != 0, localize("Не удалось создать окно", "Could not create window"));
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    auto dpi = GetDpiForSystem();
    int width = min<int>(area.right - area.left, MulDiv(1330, dpi, 96)),
        height = min<int>(area.bottom - area.top, MulDiv(875, dpi, 96));
    window = CreateWindowW(cls.lpszClassName, L"Tux Manager", WS_OVERLAPPEDWINDOW,
                           (area.left + area.right - width) / 2, (area.top + area.bottom - height) / 2, width,
                           height, nullptr, nullptr, cls.hInstance, nullptr);
    check(window != nullptr, localize("Не удалось создать окно", "Could not create window"));
#ifdef TUX_SMOKE
    ShowWindow(window, SW_SHOWNOACTIVATE);
#else
    ShowWindow(window, SW_SHOW);
#endif
    auto callback = handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [](HRESULT hr, ICoreWebView2Environment* env) {
            require(SUCCEEDED(hr) && env,
                    localize("Установите Microsoft Edge WebView2 Runtime для Windows x64.",
                             "Install Microsoft Edge WebView2 Runtime for Windows x64."));
            auto callback = handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(webReady);
            require(SUCCEEDED(env->CreateCoreWebView2Controller(window, callback.Get())),
                    localize("Ошибка запуска WebView2", "WebView2 startup error"));
        });
    require(SUCCEEDED(create(nullptr, (root / L"WebView").c_str(), nullptr, callback.Get())),
            localize("Установите Microsoft Edge WebView2 Runtime для Windows x64.",
                     "Install Microsoft Edge WebView2 Runtime for Windows x64."));
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (controller)
        controller->Close();
    view.Reset();
    controller.Reset();
    browser.close();
    ExitProcess(UINT(msg.wParam));
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    try {
        initData();
        if ((count == 3 || count == 4) && (wstring(args[1]) == L"--usb" || wstring(args[1]) == L"--reader")) {
            useEnglish = count == 4 && wstring(args[3]) == L"--en";
            return broker::run(args[1], args[2]);
        }
        LocalFree(args);
        require(SUCCEEDED(OleInitialize(nullptr)), localize("Ошибка COM", "COM error"));
        start();
        OleUninitialize();
        return 0;
    } catch (const exception& e) {
        fatal(e.what());
        return 1;
    }
}
