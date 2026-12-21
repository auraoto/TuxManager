#pragma once
#include "ext.hpp"
#include <zstd/zstd.h>
#include <miniz/miniz_tinfl.h>
#include <lzo/lzokay.hpp>
// Single-device Btrfs, native read-only parser. On-disk layout:
// https://btrfs.readthedocs.io/en/stable/dev/On-disk-format.html
namespace btrfs {
using namespace ext;
u64 qword(const Bytes& data, size_t off) {
    return number<u64>(data, off);
}
const char* corrupt() {
    return localize("Неверная структура Btrfs", "Invalid Btrfs structure");
}
void validate(const Bytes& data) {
    static const auto table = []() {
        array<u32, 256> result{};
        for (u32 i = 0; i < 256; ++i) {
            u32 x = i;
            for (int j = 0; j < 8; ++j)
                x = (x >> 1) ^ ((x & 1) ? 0x82f63b78u : 0);
            result[i] = x;
        }
        return result;
    }();
    u32 crc = ~0u;
    for (size_t i = 32; i < data.size(); i++)
        crc = table[(crc ^ data[i]) & 255] ^ (crc >> 8);
    require(~crc == dword(data, 0),
            localize("Не совпала контрольная сумма метаданных Btrfs", "Btrfs metadata checksum mismatch"));
}
Bytes decompress(const Bytes& src, u64 size, int method, u32 sector) {
    require(size > 0 && size <= chunk && src.size() <= chunk, corrupt());
    Bytes output(size);
    if (method == 1) {
        auto written = tinfl_decompress_mem_to_mem(output.data(), output.size(), src.data(), src.size(),
                                                   TINFL_FLAG_PARSE_ZLIB_HEADER);
        require(written <= size, corrupt());
        output.resize(written);
    } else if (method == 2) {
        size_t stop = dword(src, 0), pos = 4, written = 0;
        require(stop <= src.size() && stop >= 4, corrupt());
        while (pos < stop) {
            size_t pad = sector - pos % sector;
            if (pad < 4)
                pos += pad;
            auto bytes = dword(src, pos);
            pos += 4;
            require(bytes && pos <= stop && bytes <= stop - pos && written < size, corrupt());
            size_t got = 0;
            auto state = lzokay::decompress(src.data() + pos, bytes, output.data() + written,
                                            min<u64>(sector, size - written), got);
            require(state == lzokay::EResult::Success && got && got <= size - written, corrupt());
            written += got;
            pos += bytes;
        }
        output.resize(written);
    } else if (method == 3) {
        size_t actual = ZSTD_findFrameCompressedSize(src.data(), src.size());
        require(!ZSTD_isError(actual) && actual <= src.size(), corrupt());
        auto written = ZSTD_decompress(output.data(), size, src.data(), actual);
        require(!ZSTD_isError(written) && written <= size, corrupt());
        output.resize(written);
    } else
        throw runtime_error(localize("Неизвестный метод сжатия Btrfs", "Unknown Btrfs compression method"));
    return output;
}
struct Key {
    u64 object;
    unsigned kind;
    u64 offset;
    auto operator<=>(const Key&) const = default;
};
Key key(const Bytes& data, size_t p) {
    return {qword(data, p), data.at(p + 8), qword(data, p + 9)};
}
struct Ref {
    u64 tree, ino;
};
struct Record {
    string name;
    Ref ref;
    u64 size;
    u32 mode;
    bool dir() const { return (mode & 0xf000) == 0x4000; }
    bool regular() const { return (mode & 0xf000) == 0x8000; }
};
class Volume final : public FileTree {
    Handle disk;
    u64 base, capacity, device, root;
    u32 sector, nodeSize;
    struct Chunk {
        u64 bytes, physical;
    };
    map<u64, Chunk> chunks;
    map<u64, u64> roots;
    map<u64, shared_ptr<const Bytes>> cache;
    PageBuffer buffer{chunk};
    vector<Record> current;
    vector<Ref> stack;
    vector<string> names;
    Bytes physical(u64 pos, size_t n) {
        require(n && n <= chunk && pos <= capacity && n <= capacity - pos && pos % sector == 0 &&
                    n % sector == 0,
                corrupt());
        seek(disk, base + pos);
        readExact(disk, buffer.data(), DWORD(n));
        return Bytes(buffer.data(), buffer.data() + n);
    }
    Bytes read(u64 logical, size_t n) {
        auto it = chunks.upper_bound(logical);
        require(it != chunks.begin(), corrupt());
        --it;
        auto delta = logical - it->first;
        auto region = it->second;
        require(delta <= region.bytes && n <= region.bytes - delta, corrupt());
        return physical(region.physical + delta, n);
    }
    size_t addChunk(u64 start, const Bytes& data, size_t p) {
        u64 bytes = qword(data, p), flags = qword(data, p + 24), count = word(data, p + 44);
        require((flags & ~u64(0x27)) == 0 && (count == 1 || count == 2),
                localize("Поддерживаются только профили SINGLE и DUP",
                         "Only SINGLE and DUP profiles are supported"));
        require(p + 48 + 32 * count <= data.size() && qword(data, p + 48) == device, corrupt());
        auto offset = qword(data, p + 56);
        require(offset <= capacity && bytes <= capacity - offset && bytes > 0 && start <= UINT64_MAX - bytes,
                corrupt());
        chunks[start] = {bytes, offset};
        return 48 + 32 * count;
    }
    shared_ptr<const Bytes> treeBlock(u64 bytenr) {
        if (auto it = cache.find(bytenr); it != cache.end())
            return it->second;
        auto node = make_shared<Bytes>(read(bytenr, nodeSize));
        validate(*node);
        require(qword(*node, 48) == bytenr, corrupt());
        if (cache.size() >= 128)
            cache.erase(cache.begin());
        cache[bytenr] = node;
        return node;
    }
    using Visitor = function<bool(Key, const Bytes&)>;
    bool range(u64 bytenr, Key low, Key high, const Visitor& visit, int& budget, int parent = -1) {
        require(--budget >= 0, localize("Слишком большое дерево Btrfs", "Btrfs tree too large"));
        auto block = treeBlock(bytenr);
        auto& buf = *block;
        u32 count = dword(buf, 96), depth = buf.at(100), stride = depth ? 33 : 25;
        require(depth <= 8 && (parent < 0 || int(depth) + 1 == parent) && count <= (nodeSize - 101) / stride,
                corrupt());
        for (u32 i = 0; i < count; ++i) {
            size_t p = 101 + stride * i;
            auto k = key(buf, p);
            if (k > high)
                break;
            if (depth) {
                if (i + 1 < count && key(buf, p + stride) <= low)
                    continue;
                if (!range(qword(buf, p + 17), low, high, visit, budget, depth))
                    return false;
            } else if (k >= low) {
                u64 offset = 101ull + dword(buf, p + 17), n = dword(buf, p + 21);
                require(offset >= 101ull + count * stride && offset + n <= nodeSize, corrupt());
                if (!visit(k, Bytes(buf.begin() + offset, buf.begin() + offset + n)))
                    return false;
            }
        }
        return true;
    }
    void items(u64 tree, u64 object, unsigned kind, const Visitor& visit) {
        int budget = 32768;
        range(tree, {object, kind, 0}, {object, kind, UINT64_MAX}, visit, budget);
    }
    u64 treeFor(u64 id) {
        if (roots.contains(id))
            return roots[id];
        u64 ptr = 0;
        items(root, id, 132, [&](Key, const Bytes& data) {
            ptr = qword(data, 176);
            return true;
        });
        require(ptr != 0, localize("Подтом Btrfs не найден", "Btrfs subvolume not found"));
        return roots[id] = ptr;
    }
    Record record(string name, Ref ref) {
        Record result{move(name), ref, 0, 0};
        items(treeFor(ref.tree), ref.ino, 1, [&](Key, const Bytes& data) {
            result.size = qword(data, 16);
            result.mode = dword(data, 52);
            return false;
        });
        require(result.mode != 0, corrupt());
        return result;
    }
    vector<Record> children(Ref ref) {
        vector<Record> result;
        items(treeFor(ref.tree), ref.ino, 96, [&](Key, const Bytes& data) {
            auto target = key(data, 0);
            auto n = word(data, 27);
            require(n && n <= 255 && size_t(30 + n) <= data.size() && result.size() < 100000, corrupt());
            string s((const char*)data.data() + 30, n);
            require(s != ".." && s != "." && s.find('/') == string::npos && s.find('\0') == string::npos,
                    corrupt());
            if (target.kind == 1)
                result.push_back(record(s, {ref.tree, target.object}));
            else if (target.kind == 132)
                result.push_back(record(s, {target.object, 256}));
            return true;
        });
        sort(result.begin(), result.end(), [](auto& a, auto& b) {
            if (a.dir() != b.dir())
                return a.dir();
            return a.name < b.name;
        });
        return result;
    }

  public:
    Volume(Handle f, u64 offset, u64 count, u32 align)
        : disk(move(f)), base(offset), capacity(count), sector(align) {
        require(count > 65536 + 4096 && count <= INT64_MAX && offset <= INT64_MAX - count &&
                    (align == 1 || align == 512 || align == 4096),
                corrupt());
        auto sb = physical(65536, 4096);
        require(!memcmp(sb.data() + 64, "_BHRfS_M", 8) && qword(sb, 48) == 65536, corrupt());
        require(word(sb, 196) == 0, localize("Поддерживается Btrfs с CRC32C", "Btrfs requires CRC32C"));
        validate(sb);
        require(qword(sb, 136) == 1 && qword(sb, 96) == 0,
                localize("Требуется чистый однодисковый раздел Btrfs",
                         "A clean single-device Btrfs partition is required"));
        sector = dword(sb, 144);
        nodeSize = dword(sb, 148);
        root = qword(sb, 80);
        device = qword(sb, 201);
        require(sector >= 4096 && sector <= 65536 && nodeSize <= 65536 && nodeSize >= sector &&
                    !(sector & (sector - 1)) && !(nodeSize & (nodeSize - 1)),
                corrupt());
        auto sys = dword(sb, 160);
        require(sys > 0 && sys <= 2048, corrupt());
        for (size_t p = 0x32b; p < 0x32b + sys;) {
            auto k = key(sb, p);
            require(k.kind == 228, corrupt());
            p += 17;
            p += addChunk(k.offset, sb, p);
            require(p <= 0x32b + sys, corrupt());
        }
        items(qword(sb, 88), 256, 228, [&](Key k, const Bytes& data) {
            addChunk(k.offset, data, 0);
            return true;
        });
        stack.push_back({5, 256});
        require(record("", stack.back()).dir(), corrupt());
        type = "Btrfs";
        label = string((char*)sb.data() + 299, 256);
        label.resize(strlen(label.c_str()));
    }
    J list(int pos = -2) override {
        auto refs = stack;
        auto path = names;
        if (pos == -1 && refs.size() > 1) {
            refs.pop_back();
            path.pop_back();
        }
        if (pos >= 0) {
            auto& target = current.at(pos);
            require(refs.size() < 128 && target.dir(), corrupt());
            refs.push_back(target.ref);
            path.push_back(target.name);
        }
        auto entries = children(refs.back());
        J rows = J::array();
        for (auto& e : entries)
            rows.push_back(J::array({e.name, e.dir() ? "dir" : (e.regular() ? "file" : "other"), e.size}));
        current = move(entries);
        stack = move(refs);
        names = move(path);
        return J{{"type", type}, {"label", label}, {"path", names}, {"rows", move(rows)}};
    }
    u64 fileSize(int pos) override {
        auto& e = current.at(pos);
        require(e.regular() && e.size <= capacity, localize("Недопустимый размер файла или специальный файл",
                                                            "Invalid file size or special file"));
        return e.size;
    }
    void copy(int pos, u64 limit, const Sink& send) override {
        auto ref = current.at(pos).ref;
        u64 size = min(fileSize(pos), limit), done = 0;
        auto fill = [&](u64 until) {
            static const Bytes zeros(65536);
            while (done < until) {
                DWORD n = DWORD(min<u64>(until - done, zeros.size()));
                send(zeros.data(), n);
                done += n;
            }
        };
        items(treeFor(ref.tree), ref.ino, 108, [&](Key k, const Bytes& data) {
            if (k.offset >= size)
                return false;
            require(done <= k.offset && data.size() >= 21 && data[17] == 0 && word(data, 18) == 0, corrupt());
            fill(k.offset);
            int mode = data[20], method = data[16];
            u64 ram = qword(data, 8);
            if (mode == 0) {
                require(!k.offset && ram <= chunk, corrupt());
                Bytes content(data.begin() + 21, data.end());
                if (method)
                    content = decompress(content, ram, method, sector);
                require(content.size() >= size, corrupt());
                send(content.data(), DWORD(size));
                done = size;
                return false;
            }
            require(mode == 1 || mode == 2, corrupt());
            auto addr = qword(data, 21), length = qword(data, 29), start = qword(data, 37),
                 n = min(qword(data, 45), size - done);

            if (!addr || mode == 2) {
                fill(done + n);
                return done < size;
            }
            require(start <= ram && n <= ram - start && addr <= UINT64_MAX - length, corrupt());
            if (method) {
                require(length && length <= chunk, corrupt());
                auto content = decompress(read(addr, length), ram, method, sector);
                // The final decoded extent may omit padding to the next sector.
                require(start <= content.size() && n <= content.size() - start, corrupt());
                send(content.data() + start, DWORD(n));
                done += n;
            } else {
                require(start <= length && n <= length - start, corrupt());
                for (u64 offset = 0; offset < n;) {
                    auto part = min<u64>(chunk, n - offset);
                    size_t aligned = (part + sector - 1) / sector * sector;
                    require(aligned <= length - start - offset, corrupt());
                    auto bytes = read(addr + start + offset, aligned);
                    send(bytes.data(), DWORD(part));
                    done += part;
                    offset += part;
                }
            }
            return done < size;
        });
        fill(size);
    }
};
} // namespace btrfs
namespace ext {
unique_ptr<FileTree> openTree(Handle f, u64 offset, u64 n, u32 sector = 1) {
    require(n >= 4096 && n <= INT64_MAX && offset <= INT64_MAX - n,
            localize("Слишком маленький раздел", "Partition too small"));
    PageBuffer data(4096);
    seek(f, offset);
    readExact(f, data.data(), 4096);
    if (data.data()[1080] == 0x53 && data.data()[1081] == 0xef)
        return make_unique<Volume>(move(f), offset, n, sector);
    if (n >= 65536 + 4096) {
        seek(f, offset + 65536);
        readExact(f, data.data(), 4096);
        if (!memcmp(data.data() + 64, "_BHRfS_M", 8))
            return make_unique<btrfs::Volume>(move(f), offset, n, sector);
    }
    throw runtime_error(localize("Не найден поддерживаемый раздел ext2/3/4 или Btrfs",
                                 "No supported ext2/3/4 or Btrfs partition found"));
}
unique_ptr<FileTree> image(const fs::path& p) {
    auto f = file(p);
    auto n = length(f);
    return openTree(move(f), 0, n);
}
} // namespace ext
