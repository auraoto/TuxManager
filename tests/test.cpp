#define TUX_TEST
#include "assistant.hpp"
#include "broker.hpp"
#include <iostream>
using namespace std;
void test(bool condition, const string& what) {
    require(condition, "FAILED: " + what);
    cout << "OK  " << what << endl;
}
template <class F> void reject(F fn, const string& what) {
    try {
        fn();
    } catch (...) {
        test(true, what);
        return;
    }
    test(false, what);
}
void fixtures() {
    for (string kind : {"ext2", "ext3", "ext4"}) {
        auto v = ext::image(fs::path("build") / (kind + ".img"));
        auto j = v->list();
        test(j.at("type") == kind && j.at("rows").size() == 3, kind + " root");
        auto read = [&](int row, u64 length = UINT64_MAX) {
            string content;
            v->copy(row, length, [&](auto data, DWORD n) { content.append((const char*)data, n); });
            return content;
        };
        test(sha(read(2)) == "aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63",
             kind + " multi-block copy");
        test(read(2, 65).size() == 65, kind + " preview length");
        reject([&] { v->list(2); }, kind + " file as directory");
        auto home = v->list(0);
        test(read(0) == "Hello ext4!" && read(1) == "Привет!" && home.at("rows")[1][0] == "проверка.txt",
             kind + " utf-8 files");
        reject([&] { read(-1); }, kind + " invalid index");
        test(v->list(-1) == j, kind + " return to root");
    }
    auto truncated = root / L"unit.bin";
    {
        auto f = file(truncated, GENERIC_READ | GENERIC_WRITE, 0, OPEN_EXISTING);
        auto origin = file(L"build/ext4.img");
        Bytes block(4096);
        readExact(origin, block.data(), 4096);
        writeAll(f, block.data(), 4096);
    }
    reject([&] { auto invalid = ext::image(truncated); }, "truncated ext metadata");
    reject([] { auto bad = ext::image("catalog.json"); }, "non ext rejected");
}
void btrfsTests() {
    for (int i = 1; i <= 3; i++) {
        auto v = ext::image(fs::path("build") / ("bt" + to_string(i) + ".img"));
        auto listing = v->list();
        cout << dump(listing).substr(0, 320) << endl;
        auto row = [&](string name) {
            auto& r = listing.at("rows");
            for (size_t k = 0; k < r.size(); k++)
                if (r[k][0] == name)
                    return int(k);
            throw runtime_error("Not found: " + name);
        };
        auto go = [&](string name) { listing = v->list(row(name)); };
        auto read = [&](string name, u64 limit = UINT64_MAX) {
            string content;
            v->copy(row(name), limit, [&](auto data, DWORD n) { content.append((const char*)data, n); });
            return content;
        };
        if (i == 1) {
            test(read("small.txt") == "small file content goes here\n", "Btrfs inline data");
            test(read("large.txt") == string(5242880, 'a') + "\n", "Btrfs extents");
            reject([&] { read("link.txt"); }, "Btrfs symlink");
            go("path");
            go("to");
            go("a");
            test(read("file.txt") == "file in dir\n", "Btrfs directories");
        } else if (i == 2) {
            test(sha(read("zstd_lorem_ipsum.txt")) ==
                     "ac9db55e11e804c58cb5ac8baded462cd3e7a570e4f3c980298ef2b417467b1d",
                 "Btrfs varied data SHA-256");
            for (string codec : {"zstd", "zlib", "lzo"}) {
                string expected;
                for (int j = 0; j < 256; j++)
                    expected += codec;
                test(read(codec + "_inline.txt") == expected + "\n", codec + " inline");
                for (int j = 256; j < 5 * 1024 * 1024; j++)
                    expected += codec;
                test(read(codec + ".txt") == expected + "\n", codec + " full");
                test(read(codec + ".txt", 765) == expected.substr(0, 765), codec + " preview");
            }
        } else {
            go("subvol");
            test(read("small.txt") == "file in subvolume\n", "Btrfs subvolume");
            go("some");
            go("more");
            go("dirs");
            test(read("empty.txt").empty(), "Btrfs empty file");
        }
    }
}
void localTests() {
    test(useEnglish && englishPreferred(), "English on first launch");
    setLanguage(false);
    test(!useEnglish && !englishPreferred(), "Russian preference persists");
    setLanguage(true);
    test(useEnglish && englishPreferred(), "English preference restored");
    test(catalog.size() == 18 && docs.size() >= 20, "catalog and reference URLs");
    set<string> urls;
    for (auto& d : catalog) {
        require(docs.contains(d.at("id").get<string>()), "No docs");
        for (auto& o : d.at("options")) {
            auto url = o.at("url").get<string>();
            Url u(url);
            urls.insert(url);
            auto hash = o.at("hash").get<string>();
            require((hash.size() == 64 || hash.size() == 128) &&
                        hash.find_first_not_of("0123456789abcdef") == string::npos,
                    "bad digest");
        }
    }
    test(urls.size() == 55, "distinct ISO endpoints");
    test(sha("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA256");
    Hash hash(128);
    hash.add("abc", 3);
    test(hash.finish() == "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836"
                          "ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f",
         "SHA512");
    reject([] { Url("http://example.org"); }, "insecure download");
    reject([] { Url("http://example.org/v1", true); }, "remote cleartext API");
    reject([] { Url("https://user:pass@localhost"); }, "embedded credentials");
    reject([] { Url("https://example.org/v1\r\nbad"); }, "injected headers");
    auto tmp = root / L"unit.bin";
    string bytes(2 * chunk + 4096, 'a');
    bytes[42] = 'x';
    bytes.back() = 'q';
    saveSmall(tmp, bytes);
    auto input = file(tmp);
    auto dest = file(root / L"simulated-disk.bin", GENERIC_READ | GENERIC_WRITE, 0, CREATE_NEW,
                     FILE_FLAG_WRITE_THROUGH | FILE_FLAG_NO_BUFFERING);
    Progress progress = [](auto, u64, u64) {};
    disks::copyImage(input, dest, bytes.size(), sha(bytes), progress);
    test(length(dest) == length(input), "file-backed USB writer and readback");
    dest = Handle{};
    dest = file(root / L"simulated-disk.bin", GENERIC_READ | GENERIC_WRITE, 0, OPEN_EXISTING);
    seek(dest, 42);
    writeAll(dest, "a", 1);
    reject([&] { verify(dest, bytes.size(), sha(bytes), progress); }, "corruption detected");
    auto c = assistant::Config{"http://127.0.0.1:1234/v1", "test-model", "fixture-key"};
    c.save();
    test(assistant::Config::load().key == c.key && readSmall(root / L"api.dat").find(c.key) == string::npos &&
             !c.publicInfo().contains("key"),
         "DPAPI roundtrip without UI disclosure");
    string html = "<script>steal()</script><p>" + string(600, 'z') + " partitioning boot drivers</p>";
    auto text = assistant::extract(html);
    test(text.find("steal") == string::npos, "strip script");
    assistant::indexDoc("ubu", text);
    assistant::indexDoc("kernel", "kernel parameters nomodeset");
    auto results = assistant::search("ubu", "Разметка разделов и параметры ядра");
    test(results.size() == 2, "Russian query retrieves distro + kernel");
    if (getenv("TUX_TEST_PORT")) {
        c.base = string("http://127.0.0.1:") + getenv("TUX_TEST_PORT") + "/v1";
        useEnglish = false;
        auto answer = assistant::ask(c, "ubu", 0, true, "Разметка разделов и параметры ядра", J::array());
        test(answer.at("text") == "fixture answer" && answer.at("sources").size() == 2,
             "chat completions POST with context");
        useEnglish = true;
        auto en = assistant::ask(c, "ubu", 0, true, "partition kernel", J::array());
        test(en.at("text") == "fixture answer", "English assistant prompt and guide");
    }
    input = Handle{};
    fixtures();
    if (getenv("TUX_TEST_BTRFS"))
        btrfsTests();
}
void online() {
    auto silent = [](string, u64, u64) {};
    auto path = root / L"download.dat";
    J item = {{"url", "https://geo.mirror.pkgbuild.com/iso/latest/sha256sums.txt"}};
    auto hash = sha(fetch(item.at("url")));
    download(item, path, hash, silent);
    test(sha(readSmall(path)) == hash, "streaming HTTPS and verified rename");
    fs::remove(path);
    reject([&] { download(item, path, string(64, '0'), silent); }, "bad checksum");
    test(!fs::exists(path) && !fs::exists(path.wstring() + L".part"), "no unverified file");
    reject(
        [&] {
            download(item, path, hash, [](auto, u64 n, u64) {
                if (n)
                    throw runtime_error("cancel");
            });
        },
        "cancel");
    test(!fs::exists(path) && !fs::exists(path.wstring() + L".part"), "partial file cleanup");
    auto& b = distro("baz").at("options")[0];
    test(checksum(b).size() == 64, "Bazzite live checksum");
    int ok = 0;
    for (auto& [id, url] : docs)
        try {
            auto text = assistant::extract(fetch(url));
            assistant::indexDoc(id, text);
            cout << "INDEX " << id << " " << text.size() << endl;
            ok++;
        } catch (const exception& e) {
            cout << "DOC ERROR " << id << " " << e.what() << endl;
        }
    test(size_t(ok) == docs.size(), "all official references indexed");
}
void probe() {
    set<string> seen;
    int ok = 0;
    struct Complete {};
    for (auto& d : catalog)
        for (auto& o : d.at("options")) {
            if (!seen.insert(o.at("url").get<string>()).second)
                continue;
            string bytes;
            try {
                request(
                    downloadUrl(o),
                    [&](const void* p, DWORD n) {
                        bytes.append((const char*)p, n);
                        if (bytes.size() >= 65536)
                            throw Complete{};
                    },
                    32ull << 30);
            } catch (Complete&) {
            } catch (const exception& e) {
                cout << "ISO ERROR " << filenameOf(o) << " " << e.what() << endl;
                continue;
            }
            if (bytes.size() >= 65536 && bytes.find("CD001", 32768) != string::npos) {
                cout << "ISO OK " << filenameOf(o) << endl;
                ok++;
            } else
                cout << "ISO HEADER ERROR " << filenameOf(o) << endl;
        }
    test(size_t(ok) == seen.size(), "ISO9660 header for every release");
}
void resolve() {
    set<string> seen;
    int ok = 0;
    for (auto& d : catalog)
        for (size_t i = 0; i < d.at("options").size(); i++) {
            auto& o = d.at("options")[i];
            if (!seen.insert(o.at("url").get<string>()).second)
                continue;
            try {
                auto result = releases::latest(d.at("id"), i);
                cout << "METADATA " << filenameOf(result)
                     << (o.at("hash") == result.at("hash") ? " MATCH" : " UPDATED") << endl;
                ok++;
            } catch (const exception& e) {
                cout << "METADATA ERROR " << d.at("id") << " " << e.what() << endl;
            }
        }
    test(size_t(ok) == seen.size(), "verified metadata from every release source");
}
void full() {
    auto& o = distro("deb").at("options")[0];
    auto d = checksum(o);
    auto p = root / L"debian.iso";
    int last = -1;
    Progress progress = [&](string phase, u64 n, u64 size) {
        int step = size ? int(10 * n / size) : 0;
        if (step != last) {
            last = step;
            cout << phase << " " << step * 10 << "%" << endl;
        }
    };
    download(o, p, d, progress);
    auto src = file(p);
    auto dst = file(root / L"target.img", GENERIC_READ | GENERIC_WRITE, 0, CREATE_NEW);
    auto bytes = length(src);
    test(bytes > 64 * chunk, "full Debian ISO downloaded");
    disks::copyImage(src, dst, bytes, d, progress);
    test(length(dst) == bytes, "complete ISO write simulation");
}
void testBroker() {
    broker::Browser reader;
    auto result = reader.scan();
    test(result["parts"][0] == "fixture", "IPC connection");
    auto j = reader.list("mount", 0);
    test(j["type"] == "ext4", "IPC open test volume");
    Progress ignore = [](string, u64, u64) {};
    string data;
    auto sink = [&](auto p, DWORD n) { data.append((const char*)p, n); };
    reader.copy(2, false, sink, ignore);
    test(sha(data) == "aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63",
         "IPC file transfer");
    data.clear();
    reader.list("list", 0);
    reader.copy(1, true, sink, ignore);
    test(data == "Привет!", "IPC preview");
    reader.close();
}
int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    initData();
    if ((argc == 3 || argc == 4) && string(argv[1]) == "--reader") {
        useEnglish = argc == 4 && string(argv[3]) == "--en";
        try {
            return broker::run(L"--reader", wide(argv[2]));
        } catch (...) {
            return 1;
        }
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    root = fs::temp_directory_path() /
           ("TuxTest-" + to_string(GetCurrentProcessId()) + "-" + to_string(GetTickCount64()));
    if (!fs::create_directory(root))
        return 2;
    int result = 0;
    try {
        localTests();
        testBroker();
        if (getenv("TUX_TEST_ISO"))
            full();
        if (getenv("TUX_TEST_WEB"))
            online();
        if (getenv("TUX_TEST_PROBE"))
            probe();
        if (getenv("TUX_TEST_RELEASES"))
            resolve();
    } catch (const exception& e) {
        cerr << e.what() << endl;
        result = 1;
    }
    for (auto name :
         {"unit.bin", "simulated-disk.bin", "api.dat", "download.dat", "debian.iso", "target.img"})
        fs::remove(root / name);
    fs::remove(root);
    return result;
}
