#!/usr/bin/env bash
set -euo pipefail

if [[ ! -f CMakePresets.json || ! -f scripts/update-juce.sh ]]; then
    printf 'Run this script from the HybridReverb2 repository root.\n' >&2
    exit 1
fi

support=${HYBRIDREVERB2_LINUX_DEPS:-$PWD/build/linux-workspace}
mkdir -p "$support"
support=$(cd -- "$support" && pwd)
apt_dir="$support/apt"
sysroot="$support/sysroot"
libraries="$sysroot/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)"

if [[ ! -f "$support/dependencies-ready" ]]; then
    mkdir -p "$apt_dir/lists/partial" "$apt_dir/archives/partial" "$apt_dir/no-hooks" "$sysroot"
    cp /var/lib/dpkg/status "$apt_dir/status"

    # Keep APT's package lists, locks, and cache in the workspace.
    cat > "$apt_dir/apt.conf" <<EOF
Dir::Etc::Parts "$apt_dir/no-hooks";
Dir::Etc::Main "-";
Dir::State "$apt_dir";
Dir::State::Status "$apt_dir/status";
Dir::State::Lists "$apt_dir/lists";
Dir::Cache "$apt_dir";
Dir::Cache::Archives "archives";
Acquire::Languages "none";
EOF

    APT_CONFIG="$apt_dir/apt.conf" /usr/bin/apt-get update
    APT_CONFIG="$apt_dir/apt.conf" /usr/bin/apt-get install --yes --download-only --no-install-recommends \
        cmake ninja-build pkg-config xvfb ffmpeg libasound2-dev libfreetype-dev libfontconfig-dev \
        libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
        libxrandr-dev libxrender-dev libxi-dev

    shopt -s nullglob
    for package in "$apt_dir"/archives/*.deb; do
        dpkg-deb --extract "$package" "$sysroot"
    done
    shopt -u nullglob

    # Development packages may point to runtime libraries already installed on the host.
    python3 - "$libraries" <<'PY'
import sys
from pathlib import Path

libraries = Path(sys.argv[1])
for link in libraries.glob('*.so'):
    if link.is_symlink() and not link.exists():
        target = link.readlink()
        runtime = Path('/usr/lib') / libraries.name / target
        if target.parent == Path('.') and runtime.is_file():
            local_target = libraries / target
            if not local_target.is_symlink() and not local_target.exists():
                local_target.symlink_to(runtime)
PY
    touch "$support/dependencies-ready"
fi

export PATH="$sysroot/usr/bin:$PATH"
export PKG_CONFIG_PATH="$libraries/pkgconfig:$sysroot/usr/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export PKG_CONFIG_SYSROOT_DIR="$sysroot"
export LIBRARY_PATH="$libraries${LIBRARY_PATH:+:$LIBRARY_PATH}"
export LD_LIBRARY_PATH="$libraries${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export CMAKE_INCLUDE_PATH="$sysroot/usr/include${CMAKE_INCLUDE_PATH:+:$CMAKE_INCLUDE_PATH}"
export CMAKE_LIBRARY_PATH="$libraries${CMAKE_LIBRARY_PATH:+:$CMAKE_LIBRARY_PATH}"
export XDG_CACHE_HOME="$support/cache"

if [[ ! -f ../JUCE/modules/juce_core/juce_core.h ]]; then
    bash scripts/update-juce.sh
fi

cmake --preset vst3-debug
cmake --build --preset vst3-debug --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
ctest --preset vst3-debug
