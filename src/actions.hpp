#pragma once
#include "assistant.hpp"
#include "broker.hpp"
constexpr UINT incoming = WM_APP + 10, outgoing = WM_APP + 11;
void post(UINT type, J value) {
    auto ptr = make_unique<J>(move(value));
    if (PostMessageW(window, type, 0, reinterpret_cast<LPARAM>(ptr.get())))
        ptr.release();
}
void emit(J j) {
    post(outgoing, move(j));
}
void fail(string action, string why) {
    emit({{"event", "error"}, {"action", action}, {"message", why}});
}
atomic_bool busy = false, cancelTask = false, syncing = false, thinking = false;
broker::Browser browser;
assistant::Config config;
struct Verified {
    fs::path path;
    string digest, url;
};
Verified ready;
void syncDocs(bool force) {
    if (syncing.exchange(true))
        return;
    thread([force] {
        auto update = []() {
            emit({{"event", "docs"}, {"active", syncing.load()}, {"indexed", assistant::state()}});
        };
        try {
            update();
            assistant::refresh(force, update);
        } catch (const exception& e) {
            fail("docs", e.what());
        }
        syncing = false;
        update();
    }).detach();
}
template <typename F> void background(string action, F work, bool canCancel = false) {
    require(!busy.exchange(true), "Идёт другая операция");
    cancelTask = false;
    emit({{"event", "start"}, {"action", action}, {"cancel", canCancel}});
    thread([action, work = move(work), canCancel]() {
        auto hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ULONGLONG last = 0;
        Progress progress = [&](string phase, u64 done, u64 total) {
            if (canCancel && cancelTask)
                throw runtime_error("Операция отменена");
            if (done && done != total && GetTickCount64() - last < 120)
                return;
            last = GetTickCount64();
            emit({{"event", "progress"}, {"phase", phase}, {"done", done}, {"total", total}});
        };
        try {
            auto result = work(progress);
            emit({{"event", "result"}, {"action", action}, {"data", move(result)}});
        } catch (const exception& e) {
            fail(action, e.what());
        }
        if (SUCCEEDED(hr))
            CoUninitialize();
        busy = false;
        emit({{"event", "idle"}});
    }).detach();
}
fs::path dialog(bool save, wstring name, LPCWSTR title, LPCWSTR filter, LPCWSTR extension = nullptr) {
    wchar_t text[32768] = {};
    if (name.size() < 250)
        copy(name.begin(), name.end(), text);
    OPENFILENAMEW p{sizeof(p)};
    p.hwndOwner = window;
    p.lpstrTitle = title;
    p.lpstrFile = text;
    p.nMaxFile = size(text);
    p.lpstrFilter = filter;
    p.lpstrDefExt = extension;
    p.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_DONTADDTORECENT |
              OFN_NODEREFERENCELINKS | (save ? 0 : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&p) : GetOpenFileNameW(&p))) {
        require(CommDlgExtendedError() == 0, "Ошибка диалога выбора файла");
        return {};
    }
    fs::path result = text;
    if (save)
        require(!fs::exists(result), "Такой файл уже существует. Выберите новое имя для сохранения.");
    return result;
}
void openLink(string url) {
    bool ok = url == "https://wiki.archlinux.org/title/Installation_guide";
    for (auto& [id, link] : docs)
        if (link == url)
            ok = true;
    for (auto& d : catalog)
        if (d.at("home") == url)
            ok = true;
    require(ok && url.starts_with("https://"), "Неизвестный адрес");
    require(reinterpret_cast<INT_PTR>(
                ShellExecuteW(window, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOW)) > 32,
            "Не удалось открыть браузер");
}
J planState(const J& input) {
    string id = input.at("id");
    size_t idx = input.at("opt");
    bool guided = input.at("guided");
    auto& d = distro(id);
    auto& o = d.at("options").at(idx);
    // A saved plan contains only catalog choices. Never restore a disk or any consent to write.
    J flags = J::object();
    bool same = input.value("version", string()) == d.at("version").get<string>() &&
                input.value("de", string()) == o.at("de").get<string>();
    if (same && input.contains("checks") && input.at("checks").is_object()) {
        for (int i = 0; i < 6; i++)
            flags[to_string(i)] = input.at("checks").value(to_string(i), false);
    }
    return J{{"id", id},         {"opt", idx},     {"guided", guided}, {"version", d.at("version")},
             {"de", o.at("de")}, {"checks", flags}};
}
void handle(const J& m) {
    string action = m.at("action");
    if (action == "init") {
        J plan = nullptr;
#ifndef TUX_SMOKE
        try {
            plan = planState(J::parse(readSmall(root / L"plan.json", 8192)));
        } catch (...) {
        }
#endif
        emit({{"event", "init"},
              {"catalog", catalog},
              {"docs", docs},
              {"config", config.publicInfo()},
              {"motion", !fs::exists(root / L"motion-off")},
              {"plan", plan}});
        syncDocs(false);
        return;
    }
    if (action == "motion") {
        if (m.at("enabled").get<bool>())
            fs::remove(root / L"motion-off");
        else
            saveSmall(root / L"motion-off", "1");
        return;
    }
    if (action == "plan") {
        saveSmall(root / L"plan.json", dump(planState(m)));
        return;
    }
    if (action == "link") {
        openLink(m.at("url"));
        return;
    }
    if (action == "sync") {
        syncDocs(true);
        return;
    }
    if (action == "cancel") {
        cancelTask = true;
        return;
    }
    if (action == "config" || action == "forget") {
        require(!thinking, "Дождитесь ответа перед изменением настроек");
        if (action == "forget") {
            fs::remove(root / L"api.dat");
            config = {};
        } else {
            assistant::Config c{m.at("base"), m.at("model"), m.at("key")};
            while (!c.base.empty() && c.base.back() == '/')
                c.base.pop_back();
            if (c.key.empty() && c.base == config.base && !m.value("clearKey", false))
                c.key = config.key;
            c.save();
            config = move(c);
        }
        emit({{"event", "config"}, {"config", config.publicInfo()}});
        return;
    }
    if (action == "lookup") {
        string text = m.at("text"), id = m.at("id");
        require(text.size() <= 2048, "Слишком длинный запрос");
        distro(id);
        emit({{"event", "lookup"}, {"text", text}, {"passages", assistant::search(id, text)}});
        return;
    }
    if (action == "ask") {
        require(!thinking.exchange(true), "Дождитесь ответа");
        thread([m, c = config] {
            try {
                auto answer =
                    assistant::ask(c, m.at("id"), m.at("opt"), m.at("guided"), m.at("text"), m.at("history"));
                emit({{"event", "answer"}, {"data", answer}});
            } catch (const exception& e) {
                fail("ask", e.what());
            }
            thinking = false;
        }).detach();
        return;
    }
    require(!busy, "Дождитесь завершения операции");
    if (action == "latest") {
        string id = m.at("id");
        size_t idx = m.at("opt");
        string url = distro(id).at("options").at(idx).at("url");
        background(action, [=](Progress) {
            auto o = releases::latest(id, idx);
            bool changed = o.at("hash") != releases::selected(id, idx).at("hash");
            releases::remember(url, o);
            return J{{"option", o}, {"changed", changed}, {"id", id}, {"index", idx}};
        });
        return;
    }
    if (action == "download" || action == "local") {
        auto o = releases::selected(m.at("id"), m.at("opt").get<size_t>());
        bool save = action == "download";
        auto path = dialog(save, save ? wide(filenameOf(o)) : L"",
                           save ? L"Сохранить ISO под новым именем" : L"Открыть ISO выбранного выпуска",
                           L"ISO (*.iso)\0*.iso\0\0", L"iso");
        if (path.empty())
            return;
        background(
            action,
            [=](Progress notify) {
                auto expected = checksum(o);
                if (save)
                    download(o, path, expected, notify);
                else {
                    auto f = file(path);
                    verify(f, length(f), expected, notify);
                }
                ready = {path, expected, o.at("url")};
                return J{{"path", utf(path.wstring())},
                         {"hash", expected},
                         {"url", o.at("url")},
                         {"size", fs::file_size(path)}};
            },
            true);
        return;
    }
    if (action == "devices") {
        background(action, [](Progress) { return disks::devices(); });
        return;
    }
    if (action == "flash") {
        string id = m.at("id");
        int opt = m.at("opt"), disk = m.at("disk");
        auto o = releases::selected(id, opt);
        require(!ready.path.empty() && o.at("url") == ready.url &&
                    m.at("confirm").get<string>() == "USB " + to_string(disk),
                "Проверьте образ и подтверждение");
        J job = {{"id", id},
                 {"opt", opt},
                 {"disk", disk},
                 {"token", m.at("token")},
                 {"file", utf(ready.path.wstring())},
                 {"hash", ready.digest},
                 {"url", ready.url}};
        background(action, [job](Progress progress) {
            broker::Connection(true).flash(job, progress);
            return J::object();
        });
        return;
    }
    if (action == "export") {
        string text = m.at("text");
        require(text.size() <= 50000, "Слишком большой план");
        auto path = dialog(true, L"Tux-Manager.txt", L"Сохранить план установки", L"Текст (*.txt)\0*.txt\0\0",
                           L"txt");
        if (path.empty())
            return;
        require(_wcsicmp(path.extension().c_str(), L".txt") == 0, "Выберите расширение .txt");
        auto f = file(path, GENERIC_WRITE, 0, CREATE_NEW);
        writeAll(f, "\xef\xbb\xbf", 3);
        writeAll(f, text.data(), DWORD(text.size()));
        emit({{"event", "saved"}, {"path", utf(path.wstring())}});
        return;
    }
    if (action == "closeFiles") {
        browser.close();
        return;
    }
    if (action == "scan") {
        background(action, [](Progress) { return browser.scan(); });
        return;
    }
    if (action == "image") {
        auto p = dialog(false, L"", L"Выберите образ одного раздела ext или Btrfs",
                        L"Образ раздела (*.img, *.ext*, *.btrfs)\0*.img;*.ext2;*.ext3;*.ext4;*.btrfs\0Все "
                        L"файлы\0*.*\0\0");
        if (p.empty())
            return;
        background(action, [p](Progress) { return browser.open(p); });
        return;
    }
    int row = m.at("row");
    if (action == "mount" || action == "list") {
        background(action, [=](Progress) { return browser.list(action, row); });
        return;
    }
    if (action == "preview") {
        background(action, [row](Progress p) {
            string data;
            browser.copy(row, true, [&](auto d, DWORD n) { data.append((const char*)d, n); }, p);
            require(data.find('\0') == string::npos, "Двоичный файл. Сохраните копию для просмотра.");
            return J{{"text", data}};
        });
        return;
    }
    if (action == "save") {
        auto name = wide(m.at("name").get<string>());
        if (name.find_first_of(L"\\/:?*\"<>|") != wstring::npos || name.size() > 200 || name == L"." ||
            name == L"..")
            name = L"linux-file.bin";
        auto path = dialog(true, name, L"Сохранить копию в Windows", L"Все файлы\0*.*\0\0");
        if (path.empty())
            return;
        background(action, [=](Progress p) {
            auto f = file(path, GENERIC_WRITE, 0, CREATE_NEW);
            try {
                browser.copy(row, false, [&](auto d, DWORD n) { writeAll(f, d, n); }, p);
                check(FlushFileBuffers(f), "Сохранение");
            } catch (...) {
                f = Handle{};
                DeleteFileW(path.c_str());
                throw;
            }
            return J{{"path", utf(path.wstring())}};
        });
        return;
    }
    throw runtime_error("Неизвестная команда");
}
