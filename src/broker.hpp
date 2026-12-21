#pragma once
#include "disks.hpp"
// The UI always runs as the interactive user. A one-purpose helper has no WebView,
// credentials, arbitrary URL handling or capability to save arbitrary Windows files.
namespace broker {
void sendJson(HANDLE pipe, const J& value) {
    auto s = dump(value);
    require(s.size() < 32 * chunk, localize("Слишком большой ответ", "Reply too large"));
    DWORD n = DWORD(s.size());
    writeAll(pipe, &n, 4);
    writeAll(pipe, s.data(), n);
}
J receive(HANDLE pipe, DWORD limit = 32 * chunk) {
    DWORD n = 0;
    readExact(pipe, &n, 4);
    require(n && n <= limit, localize("Размер сообщения вне диапазона", "Invalid message size"));
    string s(n, 0);
    readExact(pipe, s.data(), n);
    return J::parse(s);
}
wstring pipeName(wstring token) {
    return L"\\\\.\\pipe\\TuxManager-" + token;
}
int run(wstring mode, wstring token) {
    require(token.size() == 32 && token.find_first_not_of(L"0123456789abcdef") == wstring::npos,
            localize("Некорректный идентификатор", "Invalid ID"));
    auto pipe = file(pipeName(token), GENERIC_READ | GENERIC_WRITE, 0, OPEN_EXISTING,
                     SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION);
    ULONG pid = 0;
    check(GetNamedPipeServerProcessId(pipe, &pid), localize("Неизвестный клиент", "Unknown client"));
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t path[32768];
    DWORD n = size(path);
    check(QueryFullProcessImageNameW(process, 0, path, &n),
          localize("Клиент недоступен", "Client unavailable"));
    require(fs::equivalent(path, exe), localize("Другой клиент", "Unexpected client"));
    try {
        if (mode == L"--usb") {
            auto job = receive(pipe, 65536);
            ULONGLONG last = 0;
            disks::flash(job, [&](string phase, u64 done, u64 size) {
                if (done && done < size && GetTickCount64() - last < 150)
                    return;
                last = GetTickCount64();
                try {
                    sendJson(pipe, {{"phase", phase}, {"done", done}, {"total", size}});
                } catch (...) { /* finish a confirmed write even if the UI closed */
                }
            });
            sendJson(pipe, {{"success", true}});
            return 0;
        }
        require(mode == L"--reader", localize("Некорректный режим", "Invalid mode"));
        vector<disks::Partition> parts;
        unique_ptr<ext::FileTree> volume;
#ifdef TUX_TEST
        // Tests never request elevation or enumerate the machine's disks.
        sendJson(pipe, {{"parts", J::array({"fixture"})}});
#else
        require(MessageBoxW(nullptr,
                            localize(L"Разрешить Tux Manager чтение незашифрованных разделов ext2/3/4 и "
                                     L"Btrfs на этом компьютере? Права пользователей Linux не применяются. "
                                     L"Открывайте только свои диски или диски с разрешения владельца.",
                                     L"Allow Tux Manager to read unencrypted ext2/3/4 and Btrfs partitions "
                                     L"on this computer? Linux user permissions do not apply. Only access "
                                     L"your own drives or drives you have permission to read."),

                            localize(L"Tux Manager · Файлы Linux", L"Tux Manager · Linux files"),
                            MB_YESNO | MB_DEFBUTTON2 | MB_ICONINFORMATION | MB_SETFOREGROUND) == IDYES,
                localize("Открытие отменено", "Opening cancelled"));
        sendJson(pipe, {{"parts", disks::scan(parts)}});
#endif
        for (;;) {
            auto job = receive(pipe, 4096);
            string action = job.at("action");
            int row = job.at("row");
            bool streaming = false;
            try {
                if (action == "mount") {
#ifdef TUX_TEST
                    auto next = ext::image(exe.parent_path() / L"ext4.img");
#else
                    auto next = parts.at(row).open();
#endif
                    auto list = next->list();
                    volume = move(next);
                    sendJson(pipe, list);
                } else {
                    require(bool(volume), localize("Сначала откройте раздел", "Open a partition first"));
                    if (action == "list")
                        sendJson(pipe, volume->list(row));
                    else if (action == "preview" || action == "save") {
                        u64 len = volume->fileSize(row);
                        if (action == "preview")
                            len = min<u64>(65536, len);
                        sendJson(pipe, {{"bytes", len}});
                        streaming = true;
                        volume->copy(row, len, [&](auto p, DWORD bytes) { writeAll(pipe, p, bytes); });
                    } else
                        throw runtime_error(localize("Неизвестное действие", "Unknown action"));
                }
            } catch (const exception& e) {
                if (streaming)
                    return 2;
                sendJson(pipe, {{"error", e.what()}});
            }
        }
    } catch (const exception& e) {
        try {
            sendJson(pipe, {{"error", e.what()}});
        } catch (...) {
        }
        return 1;
    }
}
struct Connection {
    Handle pipe;
    explicit Connection(bool usb) {
        BYTE random[16];
        require(BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0,
                localize("Создание канала", "Creating a pipe"));
        auto token = wide(hexString(random, 16));
        pipe = Handle(
            CreateNamedPipeW(pipeName(token).c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                             PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
                             1, chunk, chunk, 0, nullptr));
        check(pipe.valid(), localize("Канал связи", "Communication pipe"));
        auto args = wstring(usb ? L"--usb " : L"--reader ") + token + (useEnglish ? L" --en" : L"");
        SHELLEXECUTEINFOW info{sizeof(info)};
        info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        info.hwnd = window;
#ifdef TUX_TEST
        require(!usb, "USB not allowed in tests");
        info.lpVerb = L"open";
#else
        info.lpVerb = L"runas";
#endif
        info.lpFile = exe.c_str();
        info.lpParameters = args.c_str();
        info.nShow = SW_HIDE;
        check(ShellExecuteExW(&info),
              localize("Доступ администратора не предоставлен", "Administrator access was not granted"));
        Handle child(info.hProcess);
        auto start = GetTickCount64();
        for (;;) {
            if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED)
                break;
            require(
                GetLastError() == ERROR_PIPE_LISTENING && GetTickCount64() - start < 30000 &&
                    WaitForSingleObject(child, 50) == WAIT_TIMEOUT,
                localize("Не удалось подключиться к помощнику", "Could not connect to the helper process"));
        }
        ULONG id = 0;
        check(GetNamedPipeClientProcessId(pipe, &id), localize("Проверка процесса", "Checking process"));
        require(id == GetProcessId(child), localize("Неверный процесс", "Unexpected process"));
        DWORD mode = PIPE_READMODE_BYTE | PIPE_WAIT;
        check(SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr),
              localize("Режим соединения", "Connection mode"));
    }
    J reply() {
        auto j = receive(pipe);
        if (j.contains("error"))
            throw runtime_error(j.at("error").get<string>());
        return j;
    }
    void flash(J job, Progress notify) {
        sendJson(pipe, job);
        for (;;) {
            auto j = reply();
            if (j.value("success", false))
                return;
            notify(j.at("phase"), j.at("done"), j.at("total"));
        }
    }
    J command(string action, int row) {
        sendJson(pipe, {{"action", action}, {"row", row}});
        return reply();
    }
};
struct Browser {
    unique_ptr<ext::FileTree> image;
    unique_ptr<Connection> service;
    void close() {
        image.reset();
        service.reset();
    }
    J scan() {
        close();
        auto link = make_unique<Connection>(false);
        auto j = link->reply();
        if (!j.at("parts").empty())
            service = move(link);
        return j;
    }
    J open(fs::path p) {
        auto next = ext::image(p);
        auto j = next->list();
        close();
        image = move(next);
        return j;
    }
    J list(string action, int row) {
        if (image && action == "list")
            return image->list(row);
        require(bool(service), localize("Сначала выберите раздел", "Select a partition first"));
        return service->command(action, row);
    }
    void copy(int row, bool preview, const Sink& sink, Progress notify) {
        u64 limit = preview ? 65536 : UINT64_MAX;
        if (image) {
            auto n = min(limit, image->fileSize(row));
            u64 done = 0;
            image->copy(row, n, [&](auto data, DWORD count) {
                sink(data, count);
                done += count;
                notify(localize("Копирование", "Copying"), done, n);
            });
            return;
        }
        require(bool(service), localize("Сначала откройте раздел", "Open a partition first"));
        try {
            u64 n = service->command(preview ? "preview" : "save", row).at("bytes");
            require(n <= limit, localize("Неверный размер", "Invalid size"));
            Bytes bytes(chunk);
            u64 done = 0;
            while (done < n) {
                DWORD count = DWORD(min<u64>(n - done, chunk));
                readExact(service->pipe, bytes.data(), count);
                sink(bytes.data(), count);
                done += count;
                notify(localize("Копирование", "Copying"), done, n);
            }
        } catch (...) {
            close();
            throw;
        }
    }
};
} // namespace broker
