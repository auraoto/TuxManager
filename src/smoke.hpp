// Compiled only with --smoke. Screenshots are taken from our own test WebView.
bool smokeCommand(const J& m) {
    if (m.at("action") != "smoke")
        return false;
    auto label = m.at("label").get<string>();
    require(label.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == string::npos,
            "Invalid test name");
    auto dir = exe.parent_path();
    if (label == "end") {
        saveSmall(dir / "passed.log", "WebView2 OK");
        PostMessageW(window, WM_CLOSE, 0, 0);
        return true;
    }
    if (label == "error") {
        saveSmall(dir / "failed.log", dump(m));
        PostMessageW(window, WM_CLOSE, 0, 0);
        return true;
    }
    if (label == "compact") {
        SetWindowPos(window, nullptr, 0, 0, MulDiv(930, GetDpiForWindow(window), 96),
                     MulDiv(670, GetDpiForWindow(window), 96), SWP_NOMOVE | SWP_NOZORDER);
        return true;
    }
    if (label == "fixture") {
        auto data = browser.open(exe.parent_path() / L"ext4.img");
        emit({{"event", "result"}, {"action", "image"}, {"data", data}});
        return true;
    }
    ComPtr<IStream> stream;
    require(SUCCEEDED(SHCreateStreamOnFileEx((dir / (label + ".png")).c_str(),
                                             STGM_CREATE | STGM_WRITE | STGM_SHARE_EXCLUSIVE,
                                             FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &stream)),
            "test PNG");
    struct Capture final : ICoreWebView2CapturePreviewCompletedHandler {
        ComPtr<IStream> stream;
        ULONG refs = 1;
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
            if (id != IID_IUnknown && id != interfaceId<ICoreWebView2CapturePreviewCompletedHandler>())
                return E_NOINTERFACE;
            *out = this;
            AddRef();
            return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
        ULONG STDMETHODCALLTYPE Release() override {
            auto n = --refs;
            if (!n)
                delete this;
            return n;
        }
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr) override {
            stream->Commit(STGC_DEFAULT);
            return hr;
        }
    };
    ComPtr<Capture> capture;
    capture.Attach(new Capture);
    capture->stream = stream;
    view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(), capture.Get());
    return true;
}
