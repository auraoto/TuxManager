#pragma once
#include "btrfs.hpp"
#include "releases.hpp"
namespace disks {
constexpr DWORD sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
wstring physical(int id) {
    require(id >= 0 && id < 256, localize("Недопустимый номер диска", "Invalid disk number"));
    return L"\\\\.\\PhysicalDrive" + to_wstring(id);
}
template <typename T> void ioctl(HANDLE h, DWORD code, T& value) {
    DWORD got = 0;
    check(DeviceIoControl(h, code, nullptr, 0, &value, sizeof(value), &got, nullptr),
          localize("Запрос устройства", "Device query"));
}
struct Device {
    int id;
    string name, serial;
    u64 bytes;
    DWORD sector;
    string token() const { return sha(dump(J::array({id, name, serial, bytes, sector}))); }
    J info() const {
        return J{{"id", id},
                 {"name", name},
                 {"token", token()},
                 {"size", bytes},
                 {"tail", serial.size() > 4 ? serial.substr(serial.size() - 4) : serial}};
    }
};
struct Geometry {
    u64 bytes;
    DWORD sector;
};
Geometry geometry(HANDLE h) {
    alignas(DISK_GEOMETRY_EX) unsigned char storage[1024] = {};
    ioctl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, storage);
    auto* g = (DISK_GEOMETRY_EX*)storage;
    auto sector = g->Geometry.BytesPerSector;
    require(g->DiskSize.QuadPart > 0 && (sector == 512 || sector == 4096),
            localize("Неподдерживаемый сектор", "Unsupported sector size"));
    return {u64(g->DiskSize.QuadPart), sector};
}
Device inspect(HANDLE f, int id) {
    STORAGE_DEVICE_NUMBER number{};
    ioctl(f, IOCTL_STORAGE_GET_DEVICE_NUMBER, number);
    require(number.DeviceType == FILE_DEVICE_DISK && number.DeviceNumber == DWORD(id),
            localize("Изменился номер диска", "Disk number changed"));
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    alignas(STORAGE_DEVICE_DESCRIPTOR) char raw[4096] = {};
    DWORD got = 0;
    check(DeviceIoControl(f, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), raw, sizeof(raw), &got,
                          nullptr),
          localize("Тип диска", "Disk type"));
    auto* d = (STORAGE_DEVICE_DESCRIPTOR*)raw;
    require(got >= sizeof(STORAGE_DEVICE_DESCRIPTOR) && d->BusType == BusTypeUsb && d->RemovableMedia,
            localize("Допускаются только съёмные USB-накопители", "Only removable USB drives are allowed"));
    auto field = [&](DWORD offset) {
        string v;
        if (offset && offset < got) {
            while (offset < got && raw[offset]) {
                unsigned char c = raw[offset++];
                v += c >= 32 && c <= 126 ? char(c) : '?';
            }
            while (!v.empty() && v.back() == ' ')
                v.pop_back();
        }
        return v;
    };
    auto g = geometry(f);
    string serial = field(d->SerialNumberOffset);
    if (serial.empty()) {
        STORAGE_DEVICE_NUMBER_EX ex{};
        ex.Size = sizeof(ex);
        ioctl(f, IOCTL_STORAGE_GET_DEVICE_NUMBER_EX, ex);
        require(!IsEqualGUID(ex.DeviceGuid, GUID_NULL),
                localize("Нет идентификатора USB", "Missing USB identifier"));
        serial = hexString((unsigned char*)&ex.DeviceGuid, 16);
    }
    return {id, field(d->VendorIdOffset) + " " + field(d->ProductIdOffset), serial, g.bytes, g.sector};
}
J devices() {
    J list = J::array();
    for (int id = 0; id < 64; id++) {
        try {
            auto f = file(physical(id), 0, sharing);
            list.push_back(inspect(f, id).info());
        } catch (const exception&) {
        }
    }
    return list;
}
void excludePath(fs::path p, DWORD target) {
    wchar_t mount[32768], vol[MAX_PATH];
    check(GetVolumePathNameW(p.c_str(), mount, size(mount)),
          localize("Не удалось определить том", "Could not determine volume"));
    check(GetVolumeNameForVolumeMountPointW(mount, vol, size(vol)), localize("Имя тома", "Volume name"));
    wstring v = vol;
    v.pop_back();
    auto h = file(v, 0, sharing);
    VOLUME_DISK_EXTENTS x{};
    ioctl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, x);
    require(x.NumberOfDiskExtents == 1 && x.Extents[0].DiskNumber != target,
            localize("Запись на системный диск, диск программы или ISO запрещена",
                     "Cannot write to the disk containing Windows, the application or the ISO"));
}
wstring finalName(HANDLE h) {
    wchar_t name[32768];
    auto n = GetFinalPathNameByHandleW(h, name, size(name), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    require(n > 0 && n < size(name), localize("Не найден путь", "Path not found"));
    return wstring(name, n);
}
vector<Handle> lockVolumes(DWORD target) {
    vector<Handle> locks;
    wchar_t name[MAX_PATH];
    HANDLE it = FindFirstVolumeW(name, MAX_PATH);
    check(it != INVALID_HANDLE_VALUE, localize("Список томов", "Volume list"));
    struct Cleanup {
        HANDLE it;
        ~Cleanup() { FindVolumeClose(it); }
    } cleanup{it};
    do {
        auto kind = GetDriveTypeW(name);
        if (kind == DRIVE_CDROM || kind == DRIVE_REMOTE || kind == DRIVE_RAMDISK)
            continue;
        wstring vol = name;
        vol.pop_back();
        Handle h(CreateFileW(vol.c_str(), 0, sharing, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!h.valid()) {
            require(kind != DRIVE_REMOVABLE,
                    localize("Нет доступа к съёмному тому", "Cannot access removable volume"));
            continue;
        }
        VOLUME_DISK_EXTENTS x{};
        DWORD got = 0;
        if (!DeviceIoControl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, &x, sizeof(x), &got,
                             nullptr)) {
            require(GetLastError() != ERROR_MORE_DATA && kind != DRIVE_REMOVABLE,
                    localize("Невозможно безопасно проверить тома", "Cannot safely check volumes"));
            continue;
        }
        if (x.NumberOfDiskExtents != 1 || x.Extents[0].DiskNumber != target)
            continue;
        h = Handle{};
        h = file(vol, GENERIC_READ | GENERIC_WRITE, sharing);
        ioctl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, x);
        require(x.NumberOfDiskExtents == 1 && x.Extents[0].DiskNumber == target,
                localize("Изменился том", "Volume changed"));
        check(DeviceIoControl(h, FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0, &got, nullptr),
              localize("Закройте приложения, использующие флешку", "Close applications using the USB drive"));
        check(DeviceIoControl(h, FSCTL_DISMOUNT_VOLUME, nullptr, 0, nullptr, 0, &got, nullptr),
              localize("Не удалось отключить том", "Could not dismount the volume"));
        locks.push_back(move(h));
    } while (FindNextVolumeW(it, name, MAX_PATH));
    require(GetLastError() == ERROR_NO_MORE_FILES,
            localize("Ошибка перебора томов", "Could not enumerate volumes"));
    return locks;
}
void copyImage(HANDLE iso, HANDLE output, u64 n, string digest, Progress notify) {
    seek(output, 0);
    transfer(
        iso, n, [&](auto p, auto count) { writeAll(output, p, count); }, notify,
        localize("Запись USB", "Writing USB"));
    check(FlushFileBuffers(output), localize("Сброс кеша USB", "Flushing USB cache"));
    verify(output, n, digest, notify, localize("Проверка USB", "Verifying USB"));
}
void flash(const J& job, Progress notify) {
    int id = job.at("disk");
    auto opt = distro(job.at("id")).at("options").at(job.at("opt").get<size_t>());
    string digest = job.at("hash");
    if (job.at("url") != opt.at("url") || digest != opt.at("hash").get<string>()) {
        // For newer releases, independently re-resolve through the embedded list of official sites.
        opt = releases::latest(job.at("id"), job.at("opt"));
        require(job.at("url") == opt.at("url") && digest == opt.at("hash").get<string>(),
                localize("Выпуск изменился. Обновите данные ISO в каталоге.",
                         "The release changed. Refresh the ISO in the catalog."));
    }
    require(digest.size() == 64 || digest.size() == 128, localize("Нет хеша", "Missing hash"));
    auto path = wide(job.at("file").get<string>());
    require(path.size() > 3 && path[1] == ':' && path[2] == '\\' && path.find(L':', 2) == wstring::npos,
            localize("ISO должен быть на локальном диске", "Store the ISO on a local disk"));
    auto iso = file(path);
    u64 bytes = length(iso);
    require(bytes >= 64 * chunk && bytes <= 32ull * 1024 * chunk,
            localize("Проверьте размер ISO", "Check the ISO size"));
    auto disk = file(physical(id), GENERIC_READ | GENERIC_WRITE, sharing, OPEN_EXISTING,
                     FILE_FLAG_WRITE_THROUGH | FILE_FLAG_NO_BUFFERING);
    auto dev = inspect(disk, id);
    require(dev.token() == job.at("token").get<string>(),
            localize("Накопитель изменился, повторите выбор", "Drive changed. Select it again."));
    require(bytes <= dev.bytes && bytes % dev.sector == 0,
            localize("Размер или сектор флешки не подходит для ISO",
                     "The USB drive capacity or sector size is incompatible with the ISO"));
    wchar_t windows[MAX_PATH];
    check(GetWindowsDirectoryW(windows, MAX_PATH) > 0, localize("Системный каталог", "Windows directory"));
    excludePath(windows, id);
    excludePath(finalName(iso), id);
    auto program = file(exe);
    excludePath(finalName(program), id);
    verify(iso, bytes, digest, notify);
    auto warning = wide(localize("Удалить все разделы и данные на USB-диске №",
                                 "Erase ALL partitions and data on USB disk #") +
                        to_string(id) + "?\n\n" + dev.name + " · " + to_string(dev.bytes / 1000000) +
                        localize(" МБ\nИдентификатор: ", " MB\nID: ") + dev.serial +
                        localize("\n\nОбраз: ", "\n\nImage: ") + filenameOf(opt) +
                        localize("\n\nПроверьте накопитель. Отменить запись будет невозможно.",
                                 "\n\nCheck the drive carefully. This operation cannot be undone."));
    require(
        MessageBoxW(nullptr, warning.c_str(),
                    localize(L"Tux Manager · Подтвердите стирание USB", L"Tux Manager · Confirm USB erasure"),
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND) == IDYES,
        localize("Запись отменена", "Write cancelled"));
    auto locks = lockVolumes(id);
    require(inspect(disk, id).token() == dev.token(), localize("Устройство изменилось", "Device changed"));
    DWORD returned = 0;
    check(DeviceIoControl(disk, IOCTL_DISK_IS_WRITABLE, nullptr, 0, nullptr, 0, &returned, nullptr),
          localize("Накопитель защищён от записи", "Drive is write-protected"));
    // Clear a stale backup GPT so firmware does not prefer the old partition table.
    if (dev.bytes - bytes >= chunk) {
        PageBuffer zeros(chunk);
        seek(disk, dev.bytes - chunk);
        writeAll(disk, zeros.data(), chunk);
    }
    copyImage(iso, disk, bytes, digest, notify);
    DeviceIoControl(disk, IOCTL_DISK_UPDATE_PROPERTIES, nullptr, 0, nullptr, 0, &returned, nullptr);
}
struct Partition {
    int disk;
    DWORD number;
    u64 offset, bytes;
    DWORD sector;
    unique_ptr<ext::FileTree> open() const {
        return ext::openTree(file(physical(disk), GENERIC_READ, sharing), offset, bytes, sector);
    }
};
J scan(vector<Partition>& parts) {
    parts.clear();
    J result = J::array();
    for (int id = 0; id < 64; id++)
        try {
            auto f = file(physical(id), GENERIC_READ, sharing);
            auto g = geometry(f);
            Bytes b(128 * 1024);
            DWORD got;
            if (!DeviceIoControl(f, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, nullptr, 0, b.data(), DWORD(b.size()),
                                 &got, nullptr))
                continue;
            auto layout = (DRIVE_LAYOUT_INFORMATION_EX*)b.data();
            if (got < sizeof(*layout) || layout->PartitionCount > 512 ||
                offsetof(DRIVE_LAYOUT_INFORMATION_EX, PartitionEntry) +
                        sizeof(PARTITION_INFORMATION_EX) * layout->PartitionCount >
                    got)
                continue;
            for (unsigned i = 0; i < layout->PartitionCount; i++) {
                auto& p = layout->PartitionEntry[i];
                if (!p.PartitionNumber || p.StartingOffset.QuadPart < 0 || p.PartitionLength.QuadPart < 2048)
                    continue;
                Partition item{id, p.PartitionNumber, u64(p.StartingOffset.QuadPart),
                               u64(p.PartitionLength.QuadPart), g.sector};
                if (item.offset >= g.bytes || item.bytes > g.bytes - item.offset)
                    continue;
                try {
                    auto v = item.open();
                    result.push_back(J{{"disk", id},
                                       {"part", item.number},
                                       {"size", item.bytes},
                                       {"label", v->label},
                                       {"type", v->type}});
                    parts.push_back(item);
                } catch (...) {
                }
            }
        } catch (...) {
        }
    return result;
}
} // namespace disks
