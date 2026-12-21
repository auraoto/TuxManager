#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <winioctl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <wrl/client.h>
#include <WebView2.h>
#include <json.hpp>
#include <filesystem>
#include <fstream>
#include <utility>
#include <map>
#include <vector>
#include <cstring>
#include <functional>
#include <sstream>
#include <thread>
#include <atomic>
#include <mutex>
#include <set>
#include <array>
#include <charconv>
#include <chrono>
#include <algorithm>
#include <memory>
#include <cstdint>
#include <stdexcept>
using namespace std;
namespace fs = std::filesystem;
using J = nlohmann::json;
using u64 = uint64_t;
using Bytes = vector<unsigned char>;
using Microsoft::WRL::ComPtr;
using Progress = function<void(string, u64, u64)>;
using Sink = function<void(const void*, DWORD)>;
atomic_bool useEnglish{true};
template <class Char> const Char* localize(const Char* ru, const Char* en) {
    return useEnglish.load() ? en : ru;
}
void require(bool ok, const string& what) {
    if (!ok)
        throw runtime_error(what);
}
wstring wide(string_view s) {
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    require(n > 0, localize("Некорректная строка UTF-8", "Invalid UTF-8 string"));
    wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}
string utf(wstring_view s) {
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}
void check(BOOL ok, string what) {
    if (ok)
        return;
    DWORD e = GetLastError();
    wchar_t msg[512] = {};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, msg, 512,
                   nullptr);
    throw runtime_error(what + " (" + to_string(e) + ") " + utf(msg));
}
string dump(const J& j) {
    return j.dump(-1, ' ', false, J::error_handler_t::replace);
}
struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    Handle() = default;
    explicit Handle(HANDLE value) : h(value) {}
    Handle(const Handle&) = delete;
    Handle(Handle&& o) noexcept : h(exchange(o.h, INVALID_HANDLE_VALUE)) {}
    Handle& operator=(Handle o) noexcept {
        swap(h, o.h);
        return *this;
    }
    operator HANDLE() const { return h; }
    bool valid() const { return h != INVALID_HANDLE_VALUE && h != nullptr; }
    ~Handle() {
        if (valid())
            CloseHandle(h);
    }
};
Handle file(const fs::path& p, DWORD access = GENERIC_READ, DWORD share = FILE_SHARE_READ,
            DWORD mode = OPEN_EXISTING, DWORD flags = FILE_ATTRIBUTE_NORMAL) {
    Handle f(CreateFileW(p.c_str(), access, share, nullptr, mode, flags, nullptr));
    check(f.valid(), localize("Не удалось открыть ", "Could not open ") + utf(p.wstring()));
    return f;
}
u64 length(HANDLE f) {
    LARGE_INTEGER n;
    check(GetFileSizeEx(f, &n), localize("Размер файла", "File size"));
    return n.QuadPart;
}
void seek(HANDLE f, u64 offset) {
    LARGE_INTEGER p;
    p.QuadPart = offset;
    check(SetFilePointerEx(f, p, nullptr, FILE_BEGIN), localize("Смещение", "Offset"));
}
void readExact(HANDLE f, void* p, DWORD n) {
    while (n) {
        DWORD got = 0;
        check(ReadFile(f, p, n, &got, nullptr), localize("Ошибка чтения", "Read error"));
        require(got > 0, localize("Данные оборвались", "Unexpected end of data"));
        n -= got;
        p = static_cast<char*>(p) + got;
    }
}
void writeAll(HANDLE f, const void* p, DWORD n) {
    while (n) {
        DWORD put = 0;
        check(WriteFile(f, p, n, &put, nullptr), localize("Ошибка записи", "Write error"));
        require(put > 0, localize("Запись прервана", "Write interrupted"));
        n -= put;
        p = static_cast<const char*>(p) + put;
    }
}
fs::path exe, root;
HWND window = nullptr;
J catalog;
map<string, string> docs;
string resource(int id) {
    auto r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    require(r != nullptr, localize("Отсутствует ресурс", "Missing resource"));
    return string((char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
}
void initData() {
    wchar_t path[32768];
    auto n = GetModuleFileNameW(nullptr, path, size(path));
    exe = wstring(path, n);
    catalog = J::parse(resource(102));
    istringstream in(resource(103));
    string k, v;
    while (in >> k >> v)
        docs[k] = v;
}
string readSmall(fs::path p, size_t limit = 8 * 1024 * 1024) {
    auto f = file(p);
    u64 n = length(f);
    require(n <= limit, localize("Слишком большой файл", "File too large"));
    string s(n, 0);
    readExact(f, s.data(), DWORD(n));
    return s;
}
void saveSmall(fs::path p, string_view s) {
    auto temp = p;
    temp += L"." + to_wstring(GetCurrentProcessId()) + L".tmp";
    {
        auto f = file(temp, GENERIC_WRITE, 0, CREATE_NEW);
        writeAll(f, s.data(), DWORD(s.size()));
    }
    if (!MoveFileExW(temp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        auto err = GetLastError();
        DeleteFileW(temp.c_str());
        SetLastError(err);
        check(false, localize("Сохранение", "Saving"));
    }
}
bool englishPreferred() {
    return !fs::exists(root / L"russian");
}
void setLanguage(bool english) {
    if (english)
        fs::remove(root / L"russian");
    else
        saveSmall(root / L"russian", "1");
    useEnglish = english;
}
string hexString(const unsigned char* d, size_t n) {
    const char* digits = "0123456789abcdef";
    string s;
    for (size_t i = 0; i < n; ++i) {
        s += digits[d[i] >> 4];
        s += digits[d[i] & 15];
    }
    return s;
}
struct Hash {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned len;
    explicit Hash(unsigned digits = 64) : len(digits / 2) {
        require(digits == 64 || digits == 128, localize("Неизвестный алгоритм", "Unknown algorithm"));
        require(BCryptOpenAlgorithmProvider(
                    &alg, len == 32 ? BCRYPT_SHA256_ALGORITHM : BCRYPT_SHA512_ALGORITHM, nullptr, 0) == 0,
                localize("SHA недоступен", "SHA unavailable"));
        require(BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0,
                localize("Ошибка SHA", "SHA error"));
    }
    Hash(const Hash&) = delete;
    ~Hash() {
        if (hash)
            BCryptDestroyHash(hash);
        if (alg)
            BCryptCloseAlgorithmProvider(alg, 0);
    }
    void add(const void* data, DWORD size) {
        require(BCryptHashData(hash, (PUCHAR)data, size, 0) == 0, localize("Ошибка SHA", "SHA error"));
    }
    string finish() {
        Bytes digest(len);
        require(BCryptFinishHash(hash, digest.data(), len, 0) == 0, localize("Ошибка SHA", "SHA error"));
        return hexString(digest.data(), len);
    }
};
string sha(string_view s) {
    Hash h;
    h.add(s.data(), DWORD(s.size()));
    return h.finish();
}
constexpr DWORD chunk = 1024 * 1024;
// Aligned for raw reads/writes, including non-cached handles on 4 KiB drives.
class PageBuffer {
    unsigned char* ptr;

  public:
    explicit PageBuffer(size_t bytes)
        : ptr((unsigned char*)VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
        check(ptr != nullptr, localize("Выделение памяти", "Memory allocation"));
    }
    PageBuffer(const PageBuffer&) = delete;
    PageBuffer& operator=(const PageBuffer&) = delete;
    ~PageBuffer() { VirtualFree(ptr, 0, MEM_RELEASE); }
    unsigned char* data() { return ptr; }
};
void transfer(HANDLE from, u64 size, const Sink& sink, const Progress& notify, string label) {
    seek(from, 0);
    PageBuffer buf(chunk);
    u64 done = 0;
    notify(label, 0, size);
    while (done < size) {
        DWORD n = DWORD(min<u64>(chunk, size - done));
        readExact(from, buf.data(), n);
        sink(buf.data(), n);
        done += n;
        notify(label, done, size);
    }
}
void verify(HANDLE f, u64 n, string expected, Progress notify,
            string label = localize("Проверка ISO", "Verifying ISO")) {
    Hash h(unsigned(expected.size()));
    transfer(f, n, [&](auto p, auto count) { h.add(p, count); }, notify, label);
    require(
        h.finish() == expected,
        localize("Контрольная сумма не совпадает. Запись запрещена. Проверьте версию и загрузите ISO заново.",
                 "Checksum mismatch. Writing is blocked. Check the release and download the ISO again."));
}
const J& distro(string id) {
    for (auto& d : catalog)
        if (d.at("id") == id)
            return d;
    throw runtime_error(localize("Неизвестная система", "Unknown system"));
}
string filenameOf(const J& o) {
    if (o.contains("filename"))
        return o.at("filename");
    string u = o.at("url");
    return u.substr(u.rfind('/') + 1);
}
