# Gateway

[![Release](https://img.shields.io/github/v/release/MANICX100/gateway)](https://github.com/MANICX100/gateway/releases/latest)
[![CI](https://github.com/MANICX100/gateway/actions/workflows/ci.yml/badge.svg)](https://github.com/MANICX100/gateway/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Downloads](https://img.shields.io/github/downloads/MANICX100/gateway/total)](https://github.com/MANICX100/gateway/releases)
![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20%7C%20Android-green)
![C, Zig 0.16, NDK r27d](https://img.shields.io/badge/C-Zig%200.16%20%7C%20NDK%20r27d-orange)

Opens your router's page in your default browser, then exits. It has no window, settings or background process.

1. Finds the IPv4 default gateway of the active connection and opens `http://<gateway>/`.
2. If there is none, tries 24 common router addresses at once on port 80, including 192.168.1.1, 192.168.1.254 and 192.168.0.1, and opens one that answers. This takes at most one second.
3. If nothing answers, opens `http://neverssl.com/` over plain HTTP, which helps bring up Wi-Fi sign-in pages.

## Install

**Windows** (x64, ARM64 and x86) with [Scoop](https://scoop.sh):

```powershell
scoop install https://raw.githubusercontent.com/MANICX100/gateway/main/bucket/gateway.json
```

You can also download an `.exe` from the [latest release](https://github.com/MANICX100/gateway/releases/latest) and run it. It is unsigned, so SmartScreen may warn you.

**Linux** (x86_64, aarch64, armv7l and i686). The binary is static, so it works on any distribution. This also adds a menu entry:

```sh
curl -fsSL "https://github.com/MANICX100/gateway/releases/latest/download/gateway-linux-$(uname -m).tar.gz" | doas tar -xzC /usr/local
```

Replace `doas` with `sudo` if that is what you use. Run `gateway` or open **Gateway** from your menu. It opens links with `xdg-open`, or `gio`, `sensible-browser`, `x-www-browser` or `wslview` if that is missing.

**Android 5.0+**: install the [signed APK](https://github.com/MANICX100/gateway/releases/latest/download/gateway-android.apk) and tap **Gateway**.

## Details

- With several default routes, the lowest metric wins. Routes without a next hop, as VPNs often add, are skipped.
- Android skips mobile data gateways because they serve no router page. If Wi-Fi is also connected, its gateway is used. Otherwise step 2 applies.
- A gateway the system reports is opened without checking that it serves a page.
- IPv6-only networks go to step 2, since browsers cannot open link-local router addresses.
- A browser set to always use HTTPS may upgrade or warn about these addresses.
- The Android app asks for the `ACCESS_NETWORK_STATE` and `INTERNET` permissions, which need no prompt. It targets API 36 because API 37 adds a prompt for local network access.

## Build and test

Requires Zig 0.16. Android also needs JDK 17+, `zip`, SDK platform 36, build tools 36.0.0 and NDK 27.3.13750724.

```sh
./build.sh                  # or: ./build.sh linux windows android
tests/linux.sh              # simulated networks in a private namespace
pwsh tests/windows.ps1 -Exe build/dist/gateway-windows-x64.exe   # on Windows, elevated
```

Output goes to `build/dist`. APKs use the Android debug key unless `KEYSTORE` and `KEY_PASS_FILE` are set.

Everything is C. The Windows build has no C runtime and the APK contains no Java or Kotlin code. On Linux x86-64, finding the gateway and launching a stub took a median 1.36 ms in C, 1.71 ms in an equivalent Zig program and 2.20 ms in Blood (2,000 interleaved runs each).
