# Tux Manager 1.1

**English** · [Русский](README.ru.md)

Tux Manager is a C++20 and WebView2 application for Windows 10 and 11 x64. Choose a Linux distribution, verify its ISO, write a bootable USB drive and save an installation plan. You can also browse Linux files from Windows in read-only mode.

![Tux Manager showing Artix Linux](preview.png)

## Quick start

If you downloaded the source from GitHub, [build the application](#build-and-test) first. If you have the portable ZIP, extract it to an internal drive. Keep `Tux Manager.exe` and the x64 `WebView2Loader.dll` in the same folder and run the EXE normally. The app embeds the catalog, documentation URLs and interface. Keep `THIRD-PARTY.txt` with distributions of the application.

Install the [Microsoft Edge WebView2 Evergreen Runtime](https://developer.microsoft.com/microsoft-edge/webview2/) for x64 if it is missing. The application is unsigned.

English is the default language. Use **EN** or **RU** above Settings in the sidebar. The app remembers your choice for the interface, exported plan and assistant replies. Documentation excerpts keep their original language. Disable animations in **Settings → Interface** or in Windows.

## Create installation media

1. In **Catalog**, choose a distribution and desktop. **Help me choose** suggests a starting point. Press Ctrl+K to search by name, version or desktop.
2. Select **Check for updates** to refresh the selected ISO URL and hash for this session. The embedded catalog was checked on 21 December 2026. Updates track Ubuntu 26.04 LTS and NixOS 26.11 within those branches. Bazzite also refreshes its Stable checksum at download time. Changes to upstream pages may require an app update.
3. Choose **Download ISO** and save under a new filename on an internal drive. The app uses HTTPS and project servers or listed mirrors. It checks SHA-256 or SHA-512 before renaming the temporary file. **Open ISO** checks an existing file against the selected edition. If verification fails, check the project website and refresh the release. Downloads cannot resume. The app does not independently verify PGP signatures.
4. **Writing erases all data and partitions on the selected USB drive.** Back it up first. Never run the app from the target drive. Under **Write USB**, refresh the device list and check the disk number, model and capacity. Type the displayed confirmation, approve the Windows elevation prompt and review the final erase warning. The helper rechecks the image before writing.
5. Keep the drive connected until readback verification finishes. Decline any Windows formatting prompt. Save the **Installation** plan as TXT and keep it available on another device before restarting.
6. Back up important files and keep a separate copy of the BitLocker recovery key if applicable. Boot the USB drive using the firmware boot menu. The distribution installer handles partitioning and bootloader setup. Review all changes before committing them.

Only removable USB drives are eligible. Windows may identify some flash drives and external SSDs as fixed. The writer excludes disks containing Windows, the application or the ISO. It refuses ambiguous or incompatible devices. Close applications using the USB drive if a volume cannot be locked. Boot support depends on firmware, Secure Boot and the ISO.

## x86-64 catalog

The catalog covers **18 distributions, 87 selections and 55 unique ISOs**. Some choices share an image. Repeat your choice in the installer when prompted. Some installers require internet access.

| Distribution | Desktop or installer choice |
|---|---|
| [Arch Linux](https://archlinux.org/download/) | Use the bundled [archinstall](https://archinstall.archlinux.page/installing/guided.html) or the [manual guide](https://wiki.archlinux.org/title/Installation_guide). Both use the same unmodified ISO. |
| [Ubuntu](https://ubuntu.com/download/desktop) | Ubuntu, Kubuntu or Xubuntu |
| [Debian](https://www.debian.org/distrib/) | Netinst. Select your desktop again under Software selection. |
| [Linux Mint](https://linuxmint.com/download.php) | Cinnamon, MATE or Xfce |
| [CachyOS](https://cachyos.org/download/) | Choose a desktop in the online installer. |
| [Fedora](https://fedoraproject.org/) | Workstation, KDE or a Spin |
| [Nobara](https://nobaraproject.org/download.html) | Choose a desktop in the Desktop installer. |
| [Void Linux](https://voidlinux.org/download/) | Xfce or Base with glibc |
| [NixOS](https://nixos.org/download/) | Graphical installer |
| [Kali Linux](https://www.kali.org/get-kali/) | Select your desktop during software selection. |
| [Manjaro](https://manjaro.org/products/download/x86/) | KDE, Xfce or GNOME |
| [Bazzite](https://bazzite.gg/) | KDE or GNOME with GPU selection for desktop PCs |
| [EndeavourOS](https://endeavouros.com/download/) | Select a desktop during online installation. |
| [openSUSE Leap](https://get.opensuse.org/leap/) | Offline or network image. Choose KDE Plasma, GNOME or Xfce in Agama. |
| [Zorin OS](https://zorin.com/os/download/) | Core and Education with GNOME, Lite with Xfce. [Official checksums](https://help.zorin.com/docs/getting-started/check-the-integrity-of-your-copy-of-zorin-os/) |
| [Gentoo](https://www.gentoo.org/downloads/) | LiveGUI with KDE Plasma or Minimal with a console. Set up the installed desktop separately using the [AMD64 Handbook](https://wiki.gentoo.org/wiki/Handbook:AMD64/Installation/Media). |
| [elementary OS](https://elementary.io/) | Pantheon. The app requests a temporary download link and checks the hash from the [installation guide](https://elementary.io/docs/installation). |
| [Artix Linux](https://artixlinux.org/download.php) | Xfce, Cinnamon, LXDE, LXQt, MATE or KDE Plasma with OpenRC or dinit. Community GTK and Qt use OpenRC. For manual installation, choose Base with OpenRC, dinit, runit or s6. [Installation guide](https://wiki.artixlinux.org/Main/Installation) · [FAQ](https://artixlinux.org/faq.php) |

## Tux Assistant

In **Settings**, enter an OpenAI-compatible Base URL, model ID and optional key. A local example is `http://127.0.0.1:1234/v1` if your server listens there. The app appends `/chat/completions`, requests a non-streaming response and sends a Bearer token if provided. Remote endpoints require HTTPS. Enter the key again when changing the Base URL.

At startup the app indexes [20 distribution and kernel sources](docs.txt). It refreshes cached documents after seven days or on demand. **Tux Assistant → Documentation** searches locally without an API, including offline after indexing. The assistant uses retrieved passages as context and does not train model weights.

The provider receives your question, up to six prior messages, the selected distribution and desktop, installation context and up to five passages. The app excludes disk lists and files opened in the Linux browser. Keep secrets out of chat. The assistant cannot run commands. Verify advice before modifying disks.

Settings live under `%LOCALAPPDATA%\TuxManager`. [Windows DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata) protects `api.dat` for the current Windows user. Remove API settings from Settings. The app saves the distribution and checklist in `plan.json`. It does not persist USB selection, consent to erase or a separate chat log. To reset the local profile, close the app and remove its data folder.

## Linux files

Shut Linux down cleanly first. Use only your own drives or drives you have permission to access. Linux user permissions do not apply. Avoid disks in use by a virtual machine and untrusted images.

Choose **Linux files → Find partitions**. Physical access requires elevation and confirmation. Browse a partition, preview up to 64 KiB of UTF-8 text or save one regular file to a new Windows path. Search to narrow directories with more than 1,000 matches. A single partition image opens without elevation. Whole GPT/MBR disks, VHDX and installation ISOs are unsuitable for image mode.

- [ext2/3/4](https://docs.kernel.org/filesystems/ext4/index.html) with 1–4 KiB blocks, traditional pointers and extents. Inline data and bigalloc are unsupported.
- [Btrfs](https://btrfs.readthedocs.io/en/stable/dev/On-disk-format.html) on one device with CRC32C and SINGLE or DUP profiles. Supports subvolumes and Zstd, zlib and LZO compression. Verifies metadata CRCs without full file-data checksum coverage.
- No LUKS, LVM, multi-device volumes, journal replay, links or special files. Discovery scans physical disks 0–63.
- The browser opens read-only handles without a driver or drive letter. It is not a recovery tool.

## Build and test

The entry point is [src/main.cpp](src/main.cpp). Native modules live in `src/`, WebView2 assets in `ui/` and release metadata in `catalog.json`. `tests/ext-fixtures.zip` contains only ext2, ext3 and ext4 test images.

Use Python 3.10+ and x86-64 LLVM-MinGW with C++20 on Windows. Put `g++`, `gcc` and `windres` on PATH. The first build downloads the x64 loader from [Microsoft.Web.WebView2 1.0.2903.40](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.2903.40) and checks its SHA-256. The header and other dependency sources are included. No npm installation is required.

```powershell
python build.py
python build.py --test
python build.py --smoke
python package.py
```

The build produces the EXE and DLL in `dist`. Local tests use a mock API, temporary files, partition images and a non-elevated helper. The WebView2 smoke test exercises both languages, desktop selection, animations and file previews. Screenshots go to `build`. The packaging script creates portable and source ZIPs plus `SHA256SUMS.txt` in `dist`.

Set any of these environment variables to `1` before running `python build.py --test` to enable network checks.

| Variable | Check |
|---|---|
| `TUX_TEST_BTRFS` | Fetch three [dissect.btrfs fixtures](https://github.com/fox-it/dissect.btrfs/tree/ec8ea57c6036b41196b31d94e3c71fe8dd49afd7/tests) and verify archive hashes. |
| `TUX_TEST_WEB` | Index documentation and test HTTPS downloads, cancellation and hash mismatch handling. |
| `TUX_TEST_RELEASES` | Compare the catalog with upstream release metadata. |
| `TUX_TEST_PROBE` | Read the start of each ISO and check its ISO9660 signature. |
| `TUX_TEST_ISO` | Download Debian netinst and simulate a write to a file. Allow about 2 GiB of free space. |

Tests never write to physical drives. Real USB booting, elevated physical partition access and external AI providers require separate validation. See [third-party notices](THIRD-PARTY.txt).
