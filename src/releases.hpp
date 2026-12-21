#pragma once
#include "http.hpp"
#include <regex>
// Parse only project-controlled release pages. Never accept a mirror URL from
// the web UI or follow arbitrary links found in a fetched document.
namespace releases {
const char* bad() {
    return localize("Не удалось распознать выпуск. Проверьте официальный сайт проекта.",
                    "Could not identify the release. Check the official project website.");
}
string match(const string& body, const string& pattern, size_t group = 1, bool last = false) {
    regex re(pattern);
    string s;
    for (sregex_iterator it(body.begin(), body.end(), re), end; it != end; ++it) {
        s = (*it)[group].str();
        if (!last)
            break;
    }
    require(!s.empty(), bad());
    return s;
}
string parent(string url) {
    return url.substr(0, url.rfind('/') + 1);
}
string lookup(const string& sums, const string& name, size_t count = 64) {
    istringstream input(sums);
    string line;
    while (getline(input, line)) {
        if (line.find(name) == string::npos)
            continue;
        auto h = match(line, "\\b([0-9a-fA-F]{" + to_string(count) + "})\\b");
        for (auto& c : h)
            if (c >= 'A' && c <= 'F')
                c += 'a' - 'A';
        return h;
    }
    throw runtime_error(localize("В официальном списке контрольных сумм нет подходящего файла",
                                 "No matching file in the official checksum list"));
}
string gentooDigest(const string& text, const string& name) {
    // Gentoo .DIGESTS can list BLAKE2b first. Both digests have 128 digits.
    istringstream lines(text);
    string line;
    bool sha512 = false;
    while (getline(lines, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (sha512) {
            string hash, filename, extra;
            istringstream fields(line);
            if ((fields >> hash >> filename) && !(fields >> extra) && filename == name &&
                hash.size() == 128 && hash.find_first_not_of("0123456789abcdef") == string::npos)
                return hash;
        }
        sha512 = line == "# SHA512 HASH";
    }
    throw runtime_error(localize("Для выбранного образа Gentoo не найден SHA-512",
                                 "No SHA-512 found for the selected Gentoo image"));
}
J latest(string id, size_t index) {
    auto& d = distro(id);
    auto o = d.at("options").at(index);
    string old = o.at("url"), base = parent(old), de = o.at("de"), name = filenameOf(o), url, hash,
           version = d.at("version");
    auto page = [&] { return fetch(d.at("home")); };
    if (id == "arch") {
        string prefix = "https://geo.mirror.pkgbuild.com/iso/";
        auto manifest = fetch(prefix + "latest/sha256sums.txt");
        version = match(manifest, R"(archlinux-([0-9.]{10})-x86_64\.iso)");
        name = "archlinux-" + version + "-x86_64.iso";
        base = prefix + version + "/";
        hash = lookup(manifest, name);
    } else if (id == "ubu") {
        string tag = name.substr(0, name.find('-'));
        auto manifest = fetch(base + "SHA256SUMS");
        string v = match(manifest, "\\*" + tag + R"(-(26\.04(?:\.[0-9]{1,3})?)-desktop-amd64\.iso)", 1, true);
        name = tag + "-" + v + "-desktop-amd64.iso";
        hash = lookup(manifest, name);
        version = v + " LTS";
    } else if (id == "deb") {
        auto manifest = fetch(base + "SHA256SUMS");
        version = match(manifest, R"(debian-([0-9.]{2,18})-amd64-netinst\.iso)");
        name = "debian-" + version + "-amd64-netinst.iso";
        hash = lookup(manifest, name);
    } else if (id == "mint") {
        version = match(page(), R"(Download Linux Mint ([0-9]{2}(?:\.[0-9]{1,2})?) - Linux Mint)");
        base = "https://ftp.fau.de/mint/iso/stable/" + version + "/";
        name = "linuxmint-" + version + name.substr(name.find('-', 10));
        hash = lookup(fetch(base + "sha256sum.txt"), name);
    } else if (id == "cachy") {
        string prefix = "https://iso.cachyos.org/desktop/";
        // Obtain only the release number from a mirror listed by CachyOS.
        // Both the checksum and the ISO must come from iso.cachyos.org.
        auto v =
            match(fetch("https://mirror.zyner.org/cachyos/ISO/desktop/"), "href=\"([0-9]{6})/\"", 1, true);
        base = prefix + v + "/";
        name = "cachyos-desktop-linux-" + v + ".iso";
        hash = lookup(fetch(base + name + ".sha256"), name);
        version = v.substr(0, 2) + "." + v.substr(2, 2) + "." + v.substr(4);
    } else if (id == "fed") {
        auto values = J::parse(fetch("https://fedoraproject.org/releases.json"));
        string want = de == "GNOME" ? "Workstation" : (de == "KDE Plasma" ? "KDE" : de);
        int highest = 0;
        for (auto& v : values) {
            if (v.at("arch") != "x86_64" || v.at("subvariant") != want)
                continue;
            string ver = v.at("version"), link = v.at("link");
            if (ver.empty() || ver.size() > 3 || ver.find_first_not_of("0123456789") != string::npos ||
                stoi(ver) <= highest)
                continue;
            if (!link.starts_with("https://download.fedoraproject.org/pub/fedora/linux/releases/" + ver +
                                  "/") ||
                link.find("Live") == string::npos || !link.ends_with(".x86_64.iso"))
                continue;
            highest = stoi(ver);
            url = link;
            version = ver;
            hash = v.at("sha256");
        }
        require(highest > 0, bad());
    } else if (id == "nob") {
        name = match(page(), R"((Nobara-[0-9]{2}-Desktop-[0-9-]{10}\.iso)\.sha256sum)");
        version = name.substr(7, 2);
        hash = lookup(fetch(base + name + ".sha256sum"), name);
    } else if (id == "void") {
        auto manifest = fetch(base + "sha256sum.txt");
        string suffix = de == "Xfce" ? "xfce" : "base";
        auto v = match(manifest, "void-live-x86_64-([0-9]{8})-" + suffix + "\\.iso");
        name = "void-live-x86_64-" + v + "-" + suffix + ".iso";
        hash = lookup(manifest, name);
        version = v.substr(0, 4) + "." + v.substr(4, 2) + "." + v.substr(6, 2);
    } else if (id == "nix") {
        auto html = fetch("https://channels.nixos.org/nixos-26.11");
        auto path = match(
            html,
            R"((/nixos/26\.11/nixos-26\.11\.[0-9a-f.]{5,44}/nixos-graphical-26\.11\.[0-9a-f.]{5,44}-x86_64-linux\.iso))");
        auto start = html.find(path), end = html.find("</tr>", start);
        require(end != string::npos, bad());
        hash = match(html.substr(start, end - start), "<tt>([0-9a-f]{64})</tt>");
        url = "https://releases.nixos.org" + path;
    } else if (id == "kali") {
        auto manifest = fetch("https://cdimage.kali.org/current/SHA256SUMS");
        version = match(manifest, R"(kali-linux-([0-9.]{5,14})-installer-amd64\.iso)");
        name = "kali-linux-" + version + "-installer-amd64.iso";
        base = "https://cdimage.kali.org/kali-" + version + "/";
        hash = lookup(manifest, name);
    } else if (id == "man") {
        string variant = de == "GNOME" ? "gnome" : (de == "Xfce" ? "xfce" : "kde");
        url = match(page(), "(https://download\\.manjaro\\.org/" + variant + "/[0-9.]{3,15}/manjaro-" +
                                variant + "-[0-9.]{3,15}-[0-9]{6}-linux[0-9]{2,4}\\.iso)");
        version = match(url, "/" + variant + "/([0-9.]{3,15})/");
        name = url.substr(url.rfind('/') + 1);
        hash = lookup(fetch(url + ".sha256"), name);
    } else if (id == "baz") {
        hash = checksum(o);
    } else if (id == "suse") {
        auto v = match(page(), R"(url=/leap/([0-9]{2}\.[0-9]{1,2})/)");
        string mode = name.find("-offline-") != string::npos ? "offline" : "online";
        name = "Leap-" + v + "-" + mode + "-installer-x86_64.install.iso";
        base = "https://download.opensuse.org/distribution/leap/" + v + "/offline/";
        hash = lookup(fetch(base + name + ".sha512", 8192), name, 128);
        version = "Leap " + v;
    } else if (id == "zorin") {
        auto manifest = fetch(
            "https://help.zorin.com/docs/getting-started/check-the-integrity-of-your-copy-of-zorin-os/");
        string edition = de.substr(0, de.find(' '));
        string marker = " " + edition + " 64-bit:</strong> <code>";
        auto row =
            match(manifest, R"((Zorin OS [0-9]{2}(?:\.[0-9]{1,2}){0,2})" + marker + R"([0-9a-f]{64}))");
        version = row.substr(9, row.find(' ', 9) - 9);
        hash = row.substr(row.size() - 64);
        name = "Zorin-OS-" + version + "-" + edition + "-64-bit.iso";
        base = "https://ftp.halifax.rwth-aachen.de/zorinos/" + version.substr(0, 2) + "/";
    } else if (id == "gentoo") {
        string prefix = "https://distfiles.gentoo.org/releases/amd64/autobuilds/";
        string flavor = name.starts_with("livegui-") ? "livegui-amd64" : "install-amd64-minimal";
        auto manifest = fetch(prefix + "latest-" + flavor + ".txt", 16384);
        auto stamp = match(manifest, "([0-9]{8}T[0-9]{6}Z)/" + flavor + "-");
        name = flavor + "-" + stamp + ".iso";
        require(manifest.find(stamp + "/" + name + " ") != string::npos, bad());
        base = prefix + stamp + "/";
        hash = gentooDigest(fetch(base + name + ".DIGESTS", 65536), name);
        version = stamp.substr(0, 4) + "." + stamp.substr(4, 2) + "." + stamp.substr(6, 2);
    } else if (id == "elementary") {
        auto manifest = fetch(docs.at(id));
        auto row = match(
            manifest,
            R"(SHA256 hash of Downloads\\(elementaryos-[0-9.]{1,16}-stable-amd64\.[0-9]{8}\.iso:\s+[a-f0-9]{64}))");
        name = row.substr(0, row.find(':'));
        elementaryLink(page(), name);
        version = match(name, R"(elementaryos-([0-9.]{1,16})-stable-)");
        hash = row.substr(row.size() - 64);
        o["filename"] = name;
        url = old;
    } else if (id == "artix") {
        auto html = page();
        auto flavor = match(name, R"(^(artix-[a-z0-9-]+-)[0-9]{8}-x86_64\.iso$)");
        auto stamp = match(html, "/iso/" + flavor + R"(([0-9]{8})-x86_64\.iso")");
        name = flavor + stamp + "-x86_64.iso";
        hash = match(html, "([a-f0-9]{64})[ \\t]+" + flavor + stamp + R"(-x86_64\.iso(?:\s|<))");
        version = stamp.substr(0, 4) + "." + stamp.substr(4, 2) + "." + stamp.substr(6, 2);
    } else if (id == "eos") {
        name = match(
            page(),
            R"(https://mirror\.rznet\.fr/endeavouros/iso/(EndeavourOS_[a-zA-Z0-9._-]{3,85}\.iso)\.sha512sum)");
        version = match(name, R"(EndeavourOS_([a-zA-Z0-9._-]{2,60})-[0-9.]{10}\.iso)");
        replace(version.begin(), version.end(), '-', ' ');
        hash = lookup(fetch(base + name + ".sha512sum"), name, 128);
    }
    if (url.empty())
        url = base + name;
    require(url.starts_with("https://") &&
                (id == "elementary" ? url == "https://elementary.io/" : url.ends_with(".iso")) &&
                url.find("..") == string::npos &&
                url.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/:._-") == string::npos,
            bad());
    require(hash.size() == o.at("hash").get_ref<const string&>().size() &&
                hash.find_first_not_of("abcdef0123456789") == string::npos,
            bad());
    o["url"] = url;
    o["hash"] = hash;
    o["version"] = version;
    return o;
}
map<string, J> overrides;
mutex releaseLock;
void remember(const string& url, const J& option) {
    lock_guard guard(releaseLock);
    overrides[url] = option;
}
J selected(string id, size_t index) {
    lock_guard guard(releaseLock);
    auto o = distro(id).at("options").at(index);
    string url = o.at("url");
    if (auto it = overrides.find(url); it != overrides.end()) {
        auto version = it->second;
        version["de"] = o.at("de");
        if (o.contains("deEn"))
            version["deEn"] = o.at("deEn");
        return version;
    }
    return o;
}
} // namespace releases
