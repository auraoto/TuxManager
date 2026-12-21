#pragma once
#include "common.hpp"
#include <regex>
struct HttpHandle {
    HINTERNET h;
    explicit HttpHandle(HINTERNET x) : h(x) {
        check(h != nullptr, localize("Не удалось открыть соединение", "Could not open connection"));
    }
    operator HINTERNET() const { return h; }
    ~HttpHandle() { WinHttpCloseHandle(h); }
};
struct Url {
    wstring host, path;
    INTERNET_PORT port;
    bool secure;
    explicit Url(string_view url, bool local = false) {
        require(url.size() < 4096 && url.find_first_of("\r\n\t #\\") == string::npos &&
                    url.find('\0') == string::npos,
                localize("Некорректный адрес", "Invalid address"));
        auto w = wide(url);
        URL_COMPONENTS c{};
        c.dwStructSize = sizeof(c);
        c.dwHostNameLength = c.dwUrlPathLength = c.dwExtraInfoLength = c.dwUserNameLength =
            c.dwPasswordLength = DWORD(-1);
        check(WinHttpCrackUrl(w.c_str(), 0, 0, &c), localize("Проверьте URL", "Check the URL"));
        require(!c.dwUserNameLength && !c.dwPasswordLength && c.dwHostNameLength,
                localize("Проверьте имя сервера", "Check the server name"));
        host.assign(c.lpszHostName, c.dwHostNameLength);
        port = c.nPort;
        secure = c.nScheme == INTERNET_SCHEME_HTTPS;
        require(secure || (local && c.nScheme == INTERNET_SCHEME_HTTP &&
                           (host == L"localhost" || host == L"127.0.0.1" || host == L"::1")),
                localize("Нужен HTTPS или локальный HTTP-сервер", "Use HTTPS or a local HTTP server"));
        if (c.dwUrlPathLength)
            path.assign(c.lpszUrlPath, c.dwUrlPathLength);
        else
            path = L"/";
        if (c.dwExtraInfoLength)
            path.append(c.lpszExtraInfo, c.dwExtraInfoLength);
    }
};
void request(string url, const Sink& sink, u64 limit, const Progress& notify = {}, string payload = {},
             string key = {}) {
    bool post = !payload.empty();
    Url u(url, post);
    HttpHandle session(
        WinHttpOpen(L"TuxManager/1.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    WinHttpSetTimeouts(session, 12000, 15000, 30000, post ? 120000 : 30000);
    HttpHandle conn(WinHttpConnect(session, u.host.c_str(), u.port, 0));
    HttpHandle r(WinHttpOpenRequest(conn, post ? L"POST" : L"GET", u.path.c_str(), nullptr, nullptr, nullptr,
                                    u.secure ? WINHTTP_FLAG_SECURE : 0));
    DWORD policy =
        post ? WINHTTP_OPTION_REDIRECT_POLICY_NEVER : WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    check(WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)),
          localize("Политика HTTPS", "HTTPS policy"));
    DWORD flags = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    check(WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &flags, sizeof(flags)),
          localize("Параметры запроса", "Request settings"));
    wstring headers = L"Accept-Encoding: identity\r\n";
    if (post) {
        headers += L"Content-Type: application/json\r\n";
        require(key.find_first_of("\r\n") == string::npos, localize("Некорректный ключ", "Invalid key"));
        if (!key.empty())
            headers += L"Authorization: Bearer " + wide(key) + L"\r\n";
    }
    if (notify)
        notify(localize("Подключение", "Connecting"), 0, 0);
    check(WinHttpSendRequest(r, headers.c_str(), DWORD(-1), post ? payload.data() : nullptr,
                             DWORD(payload.size()), DWORD(payload.size()), 0),
          localize("Ошибка соединения", "Connection error"));
    check(WinHttpReceiveResponse(r, nullptr), localize("Нет ответа сервера", "No response from server"));
    DWORD code = 0, n = sizeof(code);
    check(WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n,
                              nullptr),
          localize("Статус HTTP", "HTTP status"));
    require(code == 200, "HTTP " + to_string(code) +
                             (post ? localize(" · Проверьте Base URL, ключ API и модель.",
                                              " · Check the Base URL, API key and model.")
                                   : localize(" · Проверьте доступность выпуска на официальном сайте.",
                                              " · Check release availability on the official website.")));
    wchar_t value[64] = {};
    n = sizeof(value);
    u64 total = 0;
    if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, value, &n, nullptr))
        total = stoull(value);
    require(total <= limit, localize("Недостаточно места или превышен лимит размера",
                                     "Not enough free space or size limit exceeded"));
    Bytes buf(chunk);
    u64 done = 0;
    for (;;) {
        DWORD got = 0;
        check(WinHttpReadData(r, buf.data(), chunk, &got),
              localize("Загрузка прервалась", "Download interrupted"));
        if (!got)
            break;
        done += got;
        require(done <= limit, localize("Превышен допустимый размер", "Size limit exceeded"));
        sink(buf.data(), got);
        if (notify)
            notify(localize("Скачивание", "Downloading"), done, total);
    }
    require(done > 0 && (!total || done == total), localize("Получен неполный файл", "Incomplete download"));
}
string fetch(string url, u64 limit = 4 * chunk, string payload = {}, string key = {}) {
    string res;
    request(url, [&](auto data, auto n) { res.append((const char*)data, n); }, limit, {}, payload, key);
    return res;
}
string checksum(const J& o) {
    string url = o.at("url"), hash = o.at("hash");
    if (url.starts_with("https://download.bazzite.gg/")) {
        auto s = fetch(url + "-CHECKSUM", 8192);
        require(s.size() >= 64 && s.find(filenameOf(o)) != string::npos &&
                    s.find_first_not_of("0123456789abcdef") == 64,
                localize("Не удалось получить SHA-256 Bazzite", "Could not retrieve the Bazzite SHA-256"));
        hash = s.substr(0, 64);
    }
    return hash;
}
// elementary publishes a short-lived URL on the project page. Keep the catalog
// identity stable, and require an exact filename match for every download.
string elementaryLink(const string& page, const string& expected) {
    static const regex pattern(
        R"rx(href="(https://dl\.elementaryos\.org/[A-Za-z0-9_=-]{1,96}/(elementaryos-[0-9.]{1,16}-stable-amd64\.[0-9]{8}\.iso))")rx");
    for (sregex_iterator it(page.begin(), page.end(), pattern), end; it != end; ++it)
        if ((*it)[2].str() == expected)
            return (*it)[1].str();
    throw runtime_error(localize("Ссылка elementary OS изменилась. Нажмите «Проверить выпуск» в каталоге.",
                                 "The elementary OS link changed. Choose Check for updates in the catalog."));
}
string downloadUrl(const J& o) {
    string url = o.at("url");
    if (url == "https://elementary.io/")
        return elementaryLink(fetch(url), filenameOf(o));
    return url;
}
void download(const J& o, const fs::path& path, const string& expected, Progress notify) {
    auto tmp = path;
    tmp += L".part";
    auto f = file(tmp, GENERIC_READ | GENERIC_WRITE, 0, CREATE_NEW);
    try {
        u64 maxSize = min<u64>(fs::space(path.parent_path()).available, 32ull << 30);
        request(downloadUrl(o), [&](auto p, auto n) { writeAll(f, p, n); }, maxSize, notify);
        check(FlushFileBuffers(f), localize("Сохранение образа", "Saving image"));
        verify(f, length(f), expected, notify);
        f = Handle{};
        check(MoveFileW(tmp.c_str(), path.c_str()),
              localize("Такой файл уже существует. Выберите другое имя.",
                       "This file already exists. Choose another name."));
    } catch (...) {
        f = Handle{};
        DeleteFileW(tmp.c_str());
        throw;
    }
}
