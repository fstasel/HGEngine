#!/usr/bin/env bash
# Multi-Platform Clean-Room Release Builder & Packager for HG Engine (1.0.0)
# Cross-compiles asset-free native binaries for:
#   1. Linux x86_64 / arm64 (.tar.gz)
#   2. Windows x86_64 (.zip)
#   3. macOS Universal arm64 + x86_64 (.app + .zip)
#   4. Android arm64-v8a (16 KB aligned libmain.so, signed .apk + Play Store .aab)
set -euo pipefail

PORT_DIR="/root/hg-sandbox/HGEngine"
BUILD_DIR="${PORT_DIR}/build"
REL_DIR="${PORT_DIR}/releases"
ZIP_BIN="/data/data/com.termux/files/usr/bin/zip"
CLANG_BIN="/data/data/com.termux/files/usr/bin/clang"

mkdir -p "${REL_DIR}/linux" "${REL_DIR}/windows" "${REL_DIR}/macos" "${REL_DIR}/android"

echo "=== [1/4] Building & Packaging Linux Release (hg_engine + .tar.gz, asset-free) ==="
rm -rf "${BUILD_DIR}"
CC="${CLANG_BIN}" cmake -B "${BUILD_DIR}" -S "${PORT_DIR}" -DHG_TARGET_OS="Linux"
cmake --build "${BUILD_DIR}" -j4

LINUX_STAGE="${REL_DIR}/linux/HGEngine-1.0.0-Linux-x86_64"
rm -rf "${LINUX_STAGE}"
mkdir -p "${LINUX_STAGE}"
cp "${BUILD_DIR}/hg_engine" "${LINUX_STAGE}/"
cp "${PORT_DIR}/platforms/linux/hg_engine.desktop" "${LINUX_STAGE}/"
cp "${PORT_DIR}/platforms/linux/hg_engine.png" "${LINUX_STAGE}/"
cp "${PORT_DIR}/platforms/README.txt" "${LINUX_STAGE}/README.txt"
cp "${PORT_DIR}/LICENSE" "${LINUX_STAGE}/LICENSE"
rm -f "${REL_DIR}/linux/HGEngine-1.0.0-Linux-x86_64.tar.gz"
tar -czf "${REL_DIR}/linux/HGEngine-1.0.0-Linux-x86_64.tar.gz" -C "${REL_DIR}/linux" "HGEngine-1.0.0-Linux-x86_64"

echo "=== [2/4] Cross-Compiling & Packaging Windows x86_64 Release (hg_engine.exe + .zip, asset-free) ==="
WIN_STAGE="${REL_DIR}/windows/HGEngine-1.0.0-Windows-x86_64"
WIN_BUILD="${PORT_DIR}/build_win64"
rm -rf "${WIN_STAGE}" "${WIN_BUILD}"
mkdir -p "${WIN_STAGE}" "${WIN_BUILD}"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/kernel32.def" -l "${WIN_BUILD}/kernel32.lib"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/user32.def"   -l "${WIN_BUILD}/user32.lib"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/gdi32.def"    -l "${WIN_BUILD}/gdi32.lib"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/winmm.def"    -l "${WIN_BUILD}/winmm.lib"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/ws2_32.def"   -l "${WIN_BUILD}/ws2_32.lib"
llvm-dlltool -m i386:x86-64 -d "${PORT_DIR}/platforms/windows/sysroot/msvcrt.def"   -l "${WIN_BUILD}/msvcrt.lib"
for f in "${PORT_DIR}"/src/*.c "${PORT_DIR}/platforms/windows/sysroot/win_sdl2_backend.c"; do
    base=$(basename "$f" .c)
    clang --target=x86_64-w64-windows-gnu -std=c11 -O2 \
        -DHG_PLATFORM_WINDOWS=1 -DHG_PLATFORM_NAME=\"Windows\" \
        -I"${PORT_DIR}/include" -I"${PORT_DIR}/platforms/windows/sysroot/include" -I/usr/include -I/usr/include/aarch64-linux-gnu \
        -Wno-incompatible-library-redeclaration -Wno-macro-redefined \
        -c "$f" -o "${WIN_BUILD}/${base}.obj"
done
clang --target=x86_64-w64-windows-gnu -std=c11 -O2 \
    -I"${PORT_DIR}/platforms/windows/sysroot/include" -I/usr/include -I/usr/include/aarch64-linux-gnu \
    -Wno-macro-redefined \
    -c "${PORT_DIR}/platforms/windows/sysroot/win_crt_entry.c" -o "${WIN_BUILD}/win_crt_entry.obj"
(cd "${PORT_DIR}/platforms/windows" && llvm-rc /FO "${WIN_BUILD}/hg_engine.res" hg_engine.rc)
lld-link /subsystem:windows /entry:WinMainCRTStartup /stack:8388608,1048576 \
    /out:"${WIN_STAGE}/hg_engine.exe" \
    "${WIN_BUILD}"/*.obj "${WIN_BUILD}/hg_engine.res" \
    "${WIN_BUILD}/kernel32.lib" "${WIN_BUILD}/user32.lib" "${WIN_BUILD}/gdi32.lib" "${WIN_BUILD}/winmm.lib" "${WIN_BUILD}/ws2_32.lib" "${WIN_BUILD}/msvcrt.lib"
rm -rf "${WIN_BUILD}"
cp "${PORT_DIR}/platforms/windows/hg_engine.ico" "${WIN_STAGE}/"
cp "${PORT_DIR}/platforms/README.txt" "${WIN_STAGE}/README.txt"
cp "${PORT_DIR}/LICENSE" "${WIN_STAGE}/LICENSE"
rm -f "${REL_DIR}/windows/HGEngine-1.0.0-Windows-x86_64.zip"
(cd "${REL_DIR}/windows" && "${ZIP_BIN}" -rq "HGEngine-1.0.0-Windows-x86_64.zip" "HGEngine-1.0.0-Windows-x86_64")

echo "=== [3/4] Cross-Compiling & Packaging macOS Universal Release (HG Engine.app + .zip, asset-free) ==="
MAC_APP="${REL_DIR}/macos/HG Engine.app/Contents"
MAC_BUILD="${PORT_DIR}/build_mac"
rm -rf "${REL_DIR}/macos/HG Engine.app" "${MAC_BUILD}"
mkdir -p "${MAC_APP}/MacOS" "${MAC_APP}/Resources" "${MAC_BUILD}/arm64" "${MAC_BUILD}/x86_64"
for f in "${PORT_DIR}"/src/*.c "${PORT_DIR}/platforms/macos/sysroot/mac_crt_shim.c"; do
    base=$(basename "$f" .c)
    clang --target=arm64-apple-macos11.0 -std=c11 -O2 \
        -U_NonNull -U__nonnull -D_GNU_SOURCE \
        -DHG_PLATFORM_MACOS=1 -DHG_PLATFORM_NAME=\"macOS\" \
        -I"${PORT_DIR}/include" -I"${PORT_DIR}/platforms/macos/sysroot/include" -I"${PORT_DIR}/platforms/windows/sysroot/include" -I/usr/include -I/usr/include/aarch64-linux-gnu \
        -Wno-incompatible-library-redeclaration -Wno-macro-redefined \
        -c "$f" -o "${MAC_BUILD}/arm64/${base}.o"
    clang --target=x86_64-apple-macos10.15 -std=c11 -O2 \
        -U_NonNull -U__nonnull -D_GNU_SOURCE \
        -DHG_PLATFORM_MACOS=1 -DHG_PLATFORM_NAME=\"macOS\" \
        -I"${PORT_DIR}/include" -I"${PORT_DIR}/platforms/macos/sysroot/include" -I"${PORT_DIR}/platforms/windows/sysroot/include" -I/usr/include -I/usr/include/aarch64-linux-gnu \
        -Wno-incompatible-library-redeclaration -Wno-macro-redefined \
        -c "$f" -o "${MAC_BUILD}/x86_64/${base}.o"
done
ld64.lld -arch arm64 -platform_version macos 11.0 11.0 \
    -rpath @executable_path/../Frameworks -rpath /opt/homebrew/lib -rpath /usr/local/lib \
    "${MAC_BUILD}"/arm64/*.o \
    "${PORT_DIR}/platforms/macos/sysroot/libSystem.B.tbd" \
    "${PORT_DIR}/platforms/macos/sysroot/libSDL2-2.0.0.tbd" \
    -o "${MAC_BUILD}/hg_engine_arm64"
ld64.lld -arch x86_64 -platform_version macos 10.15 10.15 \
    -rpath @executable_path/../Frameworks -rpath /usr/local/lib \
    "${MAC_BUILD}"/x86_64/*.o \
    "${PORT_DIR}/platforms/macos/sysroot/libSystem.B.tbd" \
    "${PORT_DIR}/platforms/macos/sysroot/libSDL2-2.0.0.tbd" \
    -o "${MAC_BUILD}/hg_engine_x86_64"
llvm-lipo -create "${MAC_BUILD}/hg_engine_arm64" "${MAC_BUILD}/hg_engine_x86_64" \
    -output "${MAC_APP}/MacOS/hg_engine"
chmod +x "${MAC_APP}/MacOS/hg_engine"
rm -rf "${MAC_BUILD}"
cp "${PORT_DIR}/platforms/macos/Info.plist" "${MAC_APP}/Info.plist"
cp "${PORT_DIR}/platforms/macos/hg_engine.icns" "${MAC_APP}/Resources/hg_engine.icns"
cp "${PORT_DIR}/platforms/README.txt" "${REL_DIR}/macos/README.txt"
cp "${PORT_DIR}/LICENSE" "${REL_DIR}/macos/LICENSE"
rm -f "${REL_DIR}/macos/HGEngine-1.0.0-macOS-Universal.zip"
(cd "${REL_DIR}/macos" && "${ZIP_BIN}" -rq "HGEngine-1.0.0-macOS-Universal.zip" "HG Engine.app" "README.txt" "LICENSE")

echo "=== [4/4] Cross-Compiling & Packaging Android arm64-v8a Release (libmain.so + signed .apk + Play Store .aab, asset-free) ==="
AND_STAGE="${REL_DIR}/android/HGEngine-Android"
AND_BUILD="${PORT_DIR}/build_android"
APK_BUILD="${PORT_DIR}/build_apk"
TOOLS_ROOT="/root/hg-sandbox/tools/root"
export LD_LIBRARY_PATH="${TOOLS_ROOT}/usr/lib:${TOOLS_ROOT}/usr/lib/aarch64-linux-gnu:${TOOLS_ROOT}/usr/lib/aarch64-linux-gnu/android:${TOOLS_ROOT}/usr/lib/7zip"
AAPT2="${TOOLS_ROOT}/usr/bin/aapt2"
ZIPALIGN="${TOOLS_ROOT}/usr/bin/zipalign"
FW_RES="${TOOLS_ROOT}/usr/share/android-framework-res/framework-res.apk"
KEYSTORE="${REL_DIR}/android/play_store/signing/hgengine-release.keystore"

rm -rf "${AND_STAGE}" "${AND_BUILD}" "${APK_BUILD}"
mkdir -p "${AND_STAGE}/app/src/main/jniLibs/arm64-v8a" "${AND_STAGE}/app/src/main/java/org/libsdl/app" "${AND_STAGE}/app/src/main/assets" "${AND_BUILD}"
cp "${PORT_DIR}/platforms/android/AndroidManifest.xml" "${AND_STAGE}/app/src/main/AndroidManifest.xml"
cp "${PORT_DIR}/platforms/android/build.gradle" "${AND_STAGE}/app/build.gradle"
cp "${PORT_DIR}/platforms/android/java/org/libsdl/app/SDLActivity.java" "${AND_STAGE}/app/src/main/java/org/libsdl/app/SDLActivity.java"
for f in "${PORT_DIR}"/src/*.c "${PORT_DIR}/platforms/android/sysroot/android_sdl2_backend.c"; do
    base=$(basename "$f" .c)
    clang --target=aarch64-unknown-linux-android26 -std=c11 -O2 -fPIC \
        -DHG_PLATFORM_ANDROID=1 -DHG_PLATFORM_NAME=\"Android\" \
        -I"${PORT_DIR}/include" \
        -isystem /data/data/com.termux/files/usr/include/aarch64-linux-android \
        -isystem /data/data/com.termux/files/usr/include \
        -Wno-incompatible-library-redeclaration -Wno-macro-redefined \
        -c "$f" -o "${AND_BUILD}/${base}.o"
done
ld.lld -shared -z max-page-size=16384 -soname libmain.so \
    "${AND_BUILD}"/*.o \
    /system/lib64/libc.so /system/lib64/libm.so /system/lib64/libdl.so /system/lib64/liblog.so /system/lib64/libandroid.so /system/lib64/libaaudio.so \
    -o "${AND_STAGE}/app/src/main/jniLibs/arm64-v8a/libmain.so"

mkdir -p "${AND_BUILD}/classes_stubs" "${AND_BUILD}/classes_app"
find "${PORT_DIR}/platforms/android/stubs" -name "*.java" > "${AND_BUILD}/stubs_sources.txt"
javac --release 8 -Xlint:-options -d "${AND_BUILD}/classes_stubs" @"${AND_BUILD}/stubs_sources.txt"
javac --release 8 -Xlint:-options -cp "${AND_BUILD}/classes_stubs" -d "${AND_BUILD}/classes_app" \
    "${PORT_DIR}/platforms/android/java/org/libsdl/app/SDLActivity.java"
/apex/com.android.art/bin/dalvikvm64 -Xmx256m \
    -cp "${TOOLS_ROOT}/data/data/com.termux/files/usr/share/dex/dx.jar" \
    dx.dx.command.Main --dex --output="${AND_BUILD}/classes.dex" "${AND_BUILD}/classes_app"

mkdir -p "${APK_BUILD}/lib/arm64-v8a" "${APK_BUILD}/assets"
cp -r "${PORT_DIR}/platforms/android/res" "${APK_BUILD}/res"
cp -r "${PORT_DIR}/platforms/android/res" "${AND_STAGE}/app/src/main/res"

"${AAPT2}" compile --dir "${APK_BUILD}/res" -o "${APK_BUILD}/res_compiled.zip"

# 1. Build & Sign Android 14..16+ Sideloadable APK (targetSdkVersion 36 + 16 KB page alignment)
"${AAPT2}" link \
    --min-sdk-version 26 \
    --target-sdk-version 36 \
    --compile-sdk-version-code 36 \
    --compile-sdk-version-name 16 \
    -I "${FW_RES}" \
    --manifest "${PORT_DIR}/platforms/android/AndroidManifest.xml" \
    -R "${APK_BUILD}/res_compiled.zip" \
    --auto-add-overlay \
    -o "${APK_BUILD}/base_res.apk"

python3 "${PORT_DIR}/platforms/android/build_apk.py" \
    "${APK_BUILD}/base_res.apk" \
    "${AND_BUILD}/classes.dex" \
    "${AND_STAGE}/app/src/main/jniLibs/arm64-v8a/libmain.so" \
    "${APK_BUILD}/assets" \
    "${APK_BUILD}/aligned.apk"

"${ZIPALIGN}" -c -p 4 "${APK_BUILD}/aligned.apk"

rm -f "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.apk"
java -cp "${TOOLS_ROOT}/usr/share/java/*" com.android.apksigner.ApkSignerTool sign \
    --ks "${KEYSTORE}" \
    --ks-key-alias hgengine \
    --ks-pass pass:hgengine1993 \
    --key-pass pass:hgengine1993 \
    --v1-signing-enabled true \
    --v2-signing-enabled true \
    --v3-signing-enabled true \
    --out "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.apk" \
    "${APK_BUILD}/aligned.apk"

# 2. Build & Sign Google Play Store Android App Bundle (.aab, targetSdkVersion 36, 16 KB page-aligned)
"${AAPT2}" link --proto-format \
    --min-sdk-version 26 \
    --target-sdk-version 36 \
    --compile-sdk-version-code 36 \
    --compile-sdk-version-name 16 \
    -I "${FW_RES}" \
    --manifest "${PORT_DIR}/platforms/android/AndroidManifest.xml" \
    -R "${APK_BUILD}/res_compiled.zip" \
    --auto-add-overlay \
    -o "${APK_BUILD}/base_proto.apk"

rm -f "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.aab"
python3 "${PORT_DIR}/platforms/android/build_aab.py" \
    "${APK_BUILD}/base_proto.apk" \
    "${AND_BUILD}/classes.dex" \
    "${AND_STAGE}/app/src/main/jniLibs/arm64-v8a/libmain.so" \
    "${APK_BUILD}/assets" \
    "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.aab"

jarsigner -sigalg SHA256withRSA -digestalg SHA-256 \
    -keystore "${KEYSTORE}" \
    -storepass hgengine1993 \
    -keypass hgengine1993 \
    "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.aab" \
    hgengine >/dev/null

java -jar "/root/hg-sandbox/tools/bundletool-all-1.17.1.jar" validate \
    --bundle="${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.aab"

cp -f "${REL_DIR}/android/HGEngine-1.0.0-Android-arm64.aab" "${REL_DIR}/android/play_store/HGEngine-1.0.0-Android-arm64.aab"

rm -rf "${AND_BUILD}" "${APK_BUILD}"

echo "=== Clean-Room Release Packaging Complete ==="
