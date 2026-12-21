#pragma once
#include "common.hpp"
// On-disk fields follow https://docs.kernel.org/filesystems/ext4/
// Windows x64 is little-endian. Never cast untrusted data to packed structures.
namespace ext {
using u32 = uint32_t;
using u16 = uint16_t;
template <typename T> T number(const Bytes& data, size_t pos) {
    require(pos <= data.size() && sizeof(T) <= data.size() - pos,
            localize("Повреждённые метаданные ext", "Corrupt ext metadata"));
    T x;
    memcpy(&x, data.data() + pos, sizeof x);
    return x;
}
u32 dword(const Bytes& b, size_t n) {
    return number<u32>(b, n);
}
u16 word(const Bytes& b, size_t n) {
    return number<u16>(b, n);
}
struct Node {
    u32 id;
    u64 bytes;
    u16 mode;
    u32 flags;
    Bytes map;
    bool dir() const { return (mode & 0xf000) == 0x4000; }
    bool regular() const { return (mode & 0xf000) == 0x8000; }
};
struct Entry {
    string name;
    Node node;
};
struct FileTree {
    string type, label;
    virtual ~FileTree() = default;
    virtual J list(int pos = -2) = 0;
    virtual u64 fileSize(int pos) = 0;
    virtual void copy(int pos, u64 limit, const Sink& send) = 0;
};
class Volume final : public FileTree {
    Handle disk;
    u64 base, size, blocks = 0, table = 0;
    u32 sector, block = 0, inodes = 0, perGroup = 0, desc = 0, inodeSize = 0;
    struct Cache {
        u64 key = UINT64_MAX;
        Bytes data;
    };
    array<Cache, 32> pages;
    PageBuffer aligned{65536};
    void readAt(u64 off, void* out, size_t n) {
        require(off <= size && n <= size - off,
                localize("Данные за границей раздела", "Data outside partition"));
        while (n) {
            constexpr u64 page = 65536;
            auto key = off / page;
            auto& cache = pages[key % pages.size()];
            if (cache.key != key) {
                auto begin = key * page;
                auto len = min(page, size - begin);
                require(len % sector == 0, localize("Неверная граница сектора", "Invalid sector alignment"));
                cache.key = UINT64_MAX;
                cache.data.resize(len);
                seek(disk, base + begin);
                readExact(disk, aligned.data(), DWORD(len));
                memcpy(cache.data.data(), aligned.data(), len);
                cache.key = key;
            }
            auto count = min(n, cache.data.size() - size_t(off % page));
            memcpy(out, cache.data.data() + off % page, count);
            off += count;
            out = (char*)out + count;
            n -= count;
        }
    }
    Bytes slice(u64 pos, size_t n) {
        Bytes data(n);
        readAt(pos, data.data(), n);
        return data;
    }
    u64 addr(u64 b) {
        require(b > 0 && b < blocks, localize("Повреждён адрес блока", "Corrupt block address"));
        return b * block;
    }
    u64 extent(const Bytes& data, u32 logical, int level = -1) {
        require(word(data, 0) == 0xf30a, localize("Повреждён заголовок extents", "Corrupt extent header"));
        u16 n = word(data, 2), depth = word(data, 6);
        require(depth <= 5 && (level < 0 || level == depth) && 12ull * (n + 1) <= data.size(),
                localize("Некорректное дерево extents", "Invalid extent tree"));
        size_t lo = 0, hi = n;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (dword(data, 12 + mid * 12) <= logical)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (!lo)
            return 0;
        size_t p = lo * 12;
        if (depth) {
            u64 child = dword(data, p + 4) + (u64(word(data, p + 8)) << 32);
            return extent(slice(addr(child), block), logical, depth - 1);
        }
        auto len = word(data, p + 4);
        u32 start = dword(data, p);
        if (start > logical || len > 32768 || logical - start >= len)
            return 0;
        return (u64(word(data, p + 6)) << 32) + dword(data, p + 8) + (logical - start);
    }
    u64 mapBlock(const Node& node, u32 logical) {
        if (node.flags & 0x80000)
            return extent(node.map, logical);
        if (logical < 12)
            return dword(node.map, logical * 4);
        u64 i = logical - 12, pointers = block / 4, span = pointers;
        for (int depth = 1; depth <= 3; depth++, span *= pointers) {
            if (i >= span) {
                i -= span;
                continue;
            }
            u64 b = dword(node.map, (11 + depth) * 4);
            for (; depth > 0; --depth) {
                if (!b)
                    return 0;
                span /= pointers;
                u32 next = 0;
                readAt(addr(b) + (i / span) * 4, &next, 4);
                b = next;
                i %= span;
            }
            return b;
        }
        throw runtime_error(localize("Слишком большой номер блока", "Block number too large"));
    }
    Node inode(u32 id) {
        require(id > 0 && id <= inodes, localize("Недопустимый inode", "Invalid inode"));
        u32 group = (id - 1) / perGroup;
        auto gd = slice(table + u64(group) * desc, desc);
        u64 first = dword(gd, 8);
        if (desc >= 64)
            first += u64(dword(gd, 40)) << 32;
        auto b = slice(addr(first) + u64((id - 1) % perGroup) * inodeSize, inodeSize);
        auto mode = word(b, 0);
        u64 bytes = dword(b, 4);
        if ((mode & 0xf000) == 0x8000 || (mode & 0xf000) == 0x4000)
            bytes += u64(dword(b, 108)) << 32;
        return {id, bytes, mode, dword(b, 32), Bytes(b.begin() + 40, b.begin() + 100)};
    }
    void readable(const Node& node) {
        require(node.regular() || node.dir(), localize("Ссылки и специальные файлы не открываются",
                                                       "Links and special files cannot be opened"));
        require(!(node.flags & (0x800 | 0x10000000 | 0x4 | 0x00100000)),
                localize("Шифрование, inline data или сжатие не поддерживаются",
                         "Encryption, inline data and compression are unsupported"));
        require(node.bytes <= size && node.bytes / block <= UINT32_MAX,
                localize("Недопустимый размер файла", "Invalid file size"));
    }
    vector<Entry> children(const Node& node) {
        readable(node);
        require(node.dir() && node.bytes <= 128 * 1024 * 1024,
                localize("Не поддерживается такой каталог", "Unsupported directory"));
        vector<Entry> result;
        Bytes b(block);
        for (u32 i = 0; u64(i) * block < node.bytes; ++i) {
            u64 physical = mapBlock(node, i);
            if (!physical)
                continue;
            readAt(addr(physical), b.data(), block);
            for (size_t p = 0; p < block;) {
                u32 id = dword(b, p);
                u16 span = word(b, p + 4);
                require(span >= 8 && span % 4 == 0 && span <= block - p,
                        localize("Некорректная запись каталога", "Invalid directory entry"));
                auto len = b[p + 6];
                require(len <= span - 8, localize("Некорректное имя файла", "Invalid filename"));
                if (id && len) {
                    string name((char*)b.data() + p + 8, len);
                    if (name != "." && name != ".." && name.find('/') == string::npos &&
                        name.find('\0') == string::npos) {
                        require(result.size() < 100000,
                                localize("Слишком большой каталог", "Directory too large"));
                        result.push_back({name, inode(id)});
                    }
                }
                p += span;
            }
        }
        sort(result.begin(), result.end(), [](auto& a, auto& b) {
            if (a.node.dir() != b.node.dir())
                return a.node.dir();
            return a.name < b.name;
        });
        return result;
    }
    vector<Entry> current;
    vector<Node> stack;
    vector<string> names;

  public:
    Volume(Handle f, u64 offset, u64 count, u32 align = 1)
        : disk(move(f)), base(offset), size(count), sector(align) {
        require(count >= 2048 && count <= INT64_MAX && offset <= INT64_MAX - count && align &&
                    count % align == 0 && offset % align == 0,
                localize("Неверная геометрия раздела", "Invalid partition geometry"));
        auto sb = slice(1024, 1024);
        require(word(sb, 56) == 0xef53,
                localize("Файловая система не ext2/3/4", "Not an ext2/3/4 file system"));
        u32 flags = dword(sb, 96), ro = dword(sb, 100);
        require((flags & ~0x322c2u) == 0 && (ro & 0x200) == 0,
                localize("Неподдерживаемые возможности ext или требуется восстановление журнала",
                         "Unsupported ext features or journal recovery required"));
        require((word(sb, 58) & 3) == 1, localize("Раздел не был корректно отключён. Проверьте его в Linux.",
                                                  "Partition was not cleanly unmounted. Check it in Linux."));
        auto log = dword(sb, 24);
        require(log <= 2, localize("Поддерживаются блоки 1–4 КиБ", "Only 1–4 KiB blocks are supported"));
        block = 1024u << log;
        blocks = dword(sb, 4);
        if (flags & 128)
            blocks += u64(dword(sb, 336)) << 32;
        require(blocks > 1 && blocks <= size / block,
                localize("Неверное число блоков", "Invalid block count"));
        size = blocks * block;
        inodes = dword(sb, 0);
        perGroup = dword(sb, 40);
        desc = (flags & 128) ? word(sb, 254) : 32;
        inodeSize = dword(sb, 76) ? word(sb, 88) : 128;
        require(perGroup && perGroup <= block * 8 && desc >= 32 && desc <= block && inodeSize >= 128 &&
                    inodeSize <= block,
                localize("Неверная геометрия ext", "Invalid ext geometry"));
        table = block == 1024 ? 2048 : block;
        type = (flags & 0x2c0) ? "ext4" : ((dword(sb, 92) & 4) ? "ext3" : "ext2");
        label = string((char*)sb.data() + 120, 16);
        label.resize(strlen(label.c_str()));
        stack.push_back(inode(2));
    }
    J list(int pos = -2) override {
        auto nodes = stack;
        auto path = names;
        if (pos == -1 && nodes.size() > 1) {
            nodes.pop_back();
            path.pop_back();
        }
        if (pos >= 0) {
            auto& e = current.at(pos);
            require(nodes.size() < 128 && e.node.dir(),
                    localize("Невозможно перейти в каталог", "Cannot enter directory"));
            nodes.push_back(e.node);
            path.push_back(e.name);
        }
        auto entries = children(nodes.back());
        J rows = J::array();
        for (auto& e : entries)
            rows.push_back(J::array(
                {e.name, e.node.dir() ? "dir" : (e.node.regular() ? "file" : "other"), e.node.bytes}));
        current = move(entries);
        stack = move(nodes);
        names = move(path);
        return J{{"type", type}, {"label", label}, {"path", names}, {"rows", move(rows)}};
    }
    u64 fileSize(int pos) override {
        auto& n = current.at(pos).node;
        readable(n);
        require(n.regular(), localize("Выберите обычный файл", "Select a regular file"));
        return n.bytes;
    }
    void copy(int pos, u64 limit, const Sink& send) override {
        u64 size = min(fileSize(pos), limit);
        auto& node = current.at(pos).node;
        Bytes b(chunk);
        u64 offset = 0;
        while (offset < size) {
            DWORD n = DWORD(min<u64>(chunk, size - offset));
            for (DWORD j = 0; j < n; j += block) {
                auto count = min<DWORD>(block, n - j);
                auto physical = mapBlock(node, u32((offset + j) / block));
                if (!physical)
                    memset(b.data() + j, 0, count);
                else
                    readAt(addr(physical), b.data() + j, count);
            }
            send(b.data(), n);
            offset += n;
        }
    }
};

} // namespace ext
