#!/usr/bin/env bash
# Usage: build.sh [linux] [windows] [android]   (default: all)
set -euo pipefail
export TZ=UTC LC_ALL=C
cd "$(dirname "$0")"
warn=(-Wall -Wextra -Werror)
mkdir -p build/dist

linux() {
    local pair arch triple stage
    for pair in x86_64:x86_64-linux-musl aarch64:aarch64-linux-musl i686:x86-linux-musl armv7l:arm-linux-musleabihf; do
        arch=${pair%%:*} triple=${pair#*:} stage=build/linux-$arch
        mkdir -p "$stage/bin" "$stage/share/applications"
        zig cc -target "$triple" -O2 -static -s "${warn[@]}" src/linux.c -o "$stage/bin/gateway"
        cp linux/gateway.desktop "$stage/share/applications/"
        chmod 755 "$stage/bin/gateway"
        chmod 644 "$stage/share/applications/gateway.desktop"
        tar --owner=0 --group=0 --numeric-owner --mtime=@946684800 -C "$stage" -cf - \
            bin/gateway share/applications/gateway.desktop |
            gzip -9n >"build/dist/gateway-linux-$arch.tar.gz"
    done
}

windows() {
    local pair arch triple major minor lib cpu
    # Without libc, zig omits the Win32 headers from its include path.
    lib=$(zig env | sed -n 's/.*lib_dir[": =]*"\(.*\)".*/\1/p')
    for pair in x64:x86_64-windows-gnu:5:2 arm64:aarch64-windows-gnu:10:0 x86:x86-windows-gnu:4:0; do
        IFS=: read -r arch triple major minor <<<"$pair"
        # The 32-bit build avoids SSE so it can run on processors from the same era.
        cpu=()
        if [[ $arch == x86 ]]; then cpu=(-mcpu=pentium); fi
        zig cc -target "$triple" "${cpu[@]}" -O2 -s "${warn[@]}" -fno-stack-protector -nostdlib \
            -isystem "$lib/libc/include/any-windows-any" \
            -Wl,--subsystem,windows,-e,start \
            "-Wl,--major-subsystem-version,$major,--minor-subsystem-version,$minor" src/windows.c \
            -lkernel32 -lshell32 -lole32 -liphlpapi -lws2_32 -o "build/dist/gateway-windows-$arch.exe"
    done
}

android() {
    local sdk=${ANDROID_HOME:-"$HOME/Android/Sdk"} pair abi out=build/android
    local ndk=${ANDROID_NDK_HOME:-"$sdk/ndk/27.3.13750724"}
    local PATH="$sdk/build-tools/36.0.0:$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
    command -v java >/dev/null || PATH="${JAVA_HOME:-/usr/lib/jvm/java}/bin:$PATH"
    rm -rf "$out"
    mkdir -p "$out"
    aapt2 compile --dir android/res -o "$out/resources.zip"
    aapt2 link -I "$sdk/platforms/android-36/android.jar" --manifest android/AndroidManifest.xml \
        -o "$out/base.apk" "$out/resources.zip"
    for pair in arm64-v8a:aarch64-linux-android armeabi-v7a:armv7a-linux-androideabi \
        x86:i686-linux-android x86_64:x86_64-linux-android; do
        abi=${pair%%:*}
        mkdir -p "$out/lib/$abi"
        "${pair#*:}21-clang" -O2 "${warn[@]}" -shared -fPIC -fvisibility=hidden \
            -Wl,-s,--no-undefined,-z,max-page-size=16384 src/android.c -o "$out/lib/$abi/libmain.so"
        touch -d @946684800 "$out/lib/$abi/libmain.so"
    done
    (cd "$out" && zip -Xq0 base.apk lib/*/libmain.so)
    zipalign -f -P 16 4 "$out/base.apk" "$out/aligned.apk"
    # Falls back to the shared debug key. Releases set KEYSTORE and KEY_PASS_FILE.
    apksigner sign --ks "${KEYSTORE:-$HOME/.android/debug.keystore}" \
        --ks-pass "${KEY_PASS_FILE:+file:}${KEY_PASS_FILE:-pass:android}" \
        --out build/dist/gateway-android.apk "$out/aligned.apk"
    rm -f build/dist/*.idsig
    apksigner verify build/dist/gateway-android.apk
    zipalign -c -P 16 4 build/dist/gateway-android.apk
}

for target in "${@:-linux windows android}"; do
    for t in $target; do "$t"; done
done
