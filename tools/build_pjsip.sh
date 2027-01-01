#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds PJSIP as static, audio-only libraries and installs them into a prefix
# that the app CMake build picks up via -DPj_DIR=<prefix>/lib/cmake/Pj.
#
#   tools/build_pjsip.sh <absolute-install-prefix> [version]
#
# Runs on macOS (bash) and Windows (Git Bash + Visual Studio developer environment).
# To build for Android instead, on Linux or macOS, set ANDROID_ABI (arm64-v8a or x86_64)
# and ANDROID_NDK_ROOT.
#
# TLS and SRTP need OpenSSL: PJSIP's CMake build stubs out the native Schannel and
# Apple backends. OpenSSL is built here as well, static and pinned, into
# <prefix>/openssl, where the app's CMakeLists.txt finds it again.
set -euo pipefail

PREFIX="${1:?usage: build_pjsip.sh <install-prefix> [version]}"
VERSION="${2:-2.17}"
OPENSSL_VERSION="3.5.10" # long-term support release
OPENSSL_SHA256="809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03"
OPENSSL_PREFIX="$PREFIX/openssl"
MACOS_TARGET="13.0"
ANDROID_ABI="${ANDROID_ABI:-}"
ANDROID_API="28" # the oldest Android that Qt 6.10 supports
WORK="$(mktemp -d)"

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) WINDOWS=1 ;;
    *) WINDOWS=0 ;;
esac

sha256() {
    if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

build_openssl() {
    echo "Building OpenSSL ${OPENSSL_VERSION} into ${OPENSSL_PREFIX}"
    local archive="$WORK/openssl.tar.gz"
    curl -fsSL -o "$archive" \
        "https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VERSION}/openssl-${OPENSSL_VERSION}.tar.gz"
    if [ "$(sha256 "$archive")" != "$OPENSSL_SHA256" ]; then
        echo "error: the OpenSSL archive has an unexpected checksum" >&2
        exit 1
    fi
    tar -xzf "$archive" -C "$WORK"
    cd "$WORK/openssl-${OPENSSL_VERSION}"

    # Libraries only. The app must not read an openssl.cnf or load modules from a
    # directory on the user's machine, hence no-autoload-config and no-module.
    local options=(no-shared no-module no-autoload-config no-apps no-tests no-docs no-legacy no-quic)
    if [ "$WINDOWS" = 1 ]; then
        # OpenSSL's Windows build needs a native Perl; the one in Git Bash is not.
        local perl="${OPENSSL_PERL:-/c/Strawberry/perl/bin/perl.exe}"
        # Git Bash has its own link.exe; put the compiler's directory first.
        PATH="$(dirname "$(command -v cl)"):$PATH"
        # Assembly code needs NASM. Without it use the constant-time C version of AES.
        command -v nasm >/dev/null || options+=(no-asm -DOPENSSL_AES_CONST_TIME)
        "$perl" Configure VC-WIN64A "${options[@]}" --libdir=lib \
            --prefix="$(cygpath -m "$OPENSSL_PREFIX")" --openssldir="$(cygpath -m "$OPENSSL_PREFIX")/ssl"
        nmake -nologo build_libs > "$WORK/openssl.log" 2>&1 || { tail -n 60 "$WORK/openssl.log"; exit 1; }
        nmake -nologo install_dev >> "$WORK/openssl.log" 2>&1 || { tail -n 60 "$WORK/openssl.log"; exit 1; }
    else
        export MACOSX_DEPLOYMENT_TARGET="$MACOS_TARGET" # ignored on other systems
        local target=()
        if [ -n "$ANDROID_ABI" ]; then
            case "$ANDROID_ABI" in
                arm64-v8a) target=(android-arm64) ;;
                x86_64)    target=(android-x86_64) ;;
                *) echo "error: unknown ANDROID_ABI '$ANDROID_ABI'" >&2; exit 1 ;;
            esac
            target+=("-D__ANDROID_API__=$ANDROID_API")
            export ANDROID_NDK_ROOT
            PATH="$(ls -d "$ANDROID_NDK_ROOT"/toolchains/llvm/prebuilt/*/bin | head -n 1):$PATH"
        fi
        ./Configure ${target[@]+"${target[@]}"} "${options[@]}" --libdir=lib \
            --prefix="$OPENSSL_PREFIX" --openssldir="$OPENSSL_PREFIX/ssl"
        make -j"$(getconf _NPROCESSORS_ONLN)" build_libs > "$WORK/openssl.log" 2>&1 || { tail -n 60 "$WORK/openssl.log"; exit 1; }
        make install_dev >> "$WORK/openssl.log" 2>&1 || { tail -n 60 "$WORK/openssl.log"; exit 1; }
    fi
    cd - >/dev/null
}

(build_openssl) # a subshell keeps its PATH and directory changes to itself

echo "Building PJSIP ${VERSION} into ${PREFIX}"
curl -fsSL "https://github.com/pjsip/pjproject/archive/refs/tags/${VERSION}.tar.gz" | tar -xz -C "$WORK"

# PJSIP asks for the public address of its audio sockets with the old RFC 3489 request
# format, which current STUN servers (e.g. coturn 4.6.3 and later) no longer answer. The
# RFC 5389 format is a pjsua setting that pjsua2 does not expose, so change its default.
core="$WORK/pjproject-${VERSION}/pjsip/src/pjsua-lib/pjsua_core.c"
perl -pi -e 's/^(\s*)(cfg->stun_ignore_failure = PJ_TRUE;)/$1$2\n$1cfg->stun_map_use_stun2 = PJ_TRUE;/' "$core"
grep -q 'cfg->stun_map_use_stun2 = PJ_TRUE;' "$core" || { echo "error: STUN default not changed" >&2; exit 1; }

# On Windows use Ninja (run from an MSVC developer environment): the Visual Studio
# generator can't build the EXCLUDE_FROM_ALL third-party targets by name.
GENERATOR=()
if [ "$WINDOWS" = 1 ]; then
    GENERATOR=(-G Ninja -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl)
fi
if [ -n "$ANDROID_ABI" ]; then
    # Sound goes through Android's own AudioRecord and AudioTrack (PJSIP's JNI backend), so
    # no Oboe library is needed. The NDK looks for libraries only under its root paths.
    # Without pkg-config, CMake's FindOpenSSL can't add what the build machine's own OpenSSL
    # depends on (zstd, for example) to ours.
    GENERATOR=(-DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake"
               -DANDROID_ABI="$ANDROID_ABI" -DANDROID_PLATFORM="android-$ANDROID_API"
               -DANDROID_STL=c++_shared -DCMAKE_FIND_ROOT_PATH="$OPENSSL_PREFIX"
               -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE
               -DPJMEDIA_WITH_AUDIODEV_OBOE=OFF)
fi

# DTLS-SRTP has no CMake option. CMake adds these variables to its default flags.
export CFLAGS="${CFLAGS:-} -DPJMEDIA_SRTP_HAS_DTLS=1"
export CXXFLAGS="${CXXFLAGS:-} -DPJMEDIA_SRTP_HAS_DTLS=1"

# ${arr[@]+...}: macOS bash 3.2 treats an empty array as unbound under `set -u`.
cmake ${GENERATOR[@]+"${GENERATOR[@]}"} -S "$WORK/pjproject-${VERSION}" -B "$WORK/build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOS_TARGET" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF \
    -DPJ_SKIP_EXPERIMENTAL_NOTICE=ON \
    -DPJLIB_WITH_SSL=openssl \
    -DOPENSSL_ROOT_DIR="$OPENSSL_PREFIX" \
    -DOPENSSL_USE_STATIC_LIBS=TRUE \
    -DPJNATH_WITH_UPNP=OFF \
    -DPJMEDIA_WITH_VIDEO=OFF \
    -DPJMEDIA_WITH_AUDIODEV_WASAPI=OFF \
    -DPJMEDIA_WITH_OPUS_CODEC=OFF \
    -DPJMEDIA_WITH_G7221_CODEC=OFF \
    -DPJMEDIA_WITH_ILBC_CODEC=OFF \
    -DPJMEDIA_WITH_SILK_CODEC=OFF \
    -DPJMEDIA_WITH_BCG729_CODEC=OFF \
    -DPJMEDIA_WITH_LYRA_CODEC=OFF \
    -DPJMEDIA_WITH_OPENCORE_AMRNB_CODEC=OFF \
    -DPJMEDIA_WITH_OPENCORE_AMRWB_CODEC=OFF

# PJSIP quietly turns TLS off when it can't find OpenSSL, and a system copy of OpenSSL
# must not slip in: its version could differ from the library the app links.
expected="$OPENSSL_PREFIX/include"
if [ "$WINDOWS" = 1 ]; then expected="$(cygpath -m "$expected")"; fi
if ! grep '^OPENSSL_INCLUDE_DIR' "$WORK/build/CMakeCache.txt" | grep -qiF "$expected"; then
    grep -E '^(OPENSSL|LIB_EAY|SSL_EAY)' "$WORK/build/CMakeCache.txt" >&2 || true
    echo "error: PJSIP did not pick up the OpenSSL build in ${OPENSSL_PREFIX}" >&2
    exit 1
fi

cmake --build "$WORK/build" --config Release --parallel

# Bundled third-party libs are EXCLUDE_FROM_ALL, yet PjTargets.cmake exports all of
# them; build the ones nothing links (e.g. libyuv without video) so install finds them.
# G.722.1 and iLBC are built only for that reason: their codecs are disabled above
# (unclear licenses, see NOTICE.md), so nothing in the app links them.
# Targets missing on a platform are skipped; a lib that is exported but still
# missing makes the app configure step fail loudly.
for dep in g7221 gsm ilbc resample speex srtp yuv webrtc webrtc_aec3; do
    cmake --build "$WORK/build" --config Release --parallel --target "$dep" \
        || echo "note: bundled target '$dep' not available, skipped"
done

cmake --install "$WORK/build" --config Release

if ! grep -Eq '^#define PJ_HAS_SSL_SOCK +1' "$PREFIX/include/pj/compat/os_auto.h"; then
    echo "error: PJSIP was built without TLS" >&2
    exit 1
fi

rm -rf "$WORK"
echo "PJSIP installed to ${PREFIX}"
