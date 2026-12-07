#!/bin/bash
#
# CI - build job
#
# Runs in a plain ubuntu:26.04 image (issue #298) - no more custom
# pre-baked ci-build image, the whole point of that image was working
# around older series ppa:mutlaqja/ppa stopped publishing for; 26.04
# itself gets everything live from it, same recipe as
# .github/workflows/cmake.yml.
#
set -e

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends ca-certificates wget software-properties-common
add-apt-repository -y ppa:mutlaqja/ppa
apt-get update
apt-get install -y \
    build-essential cmake git npm file dpkg-dev \
    qt6-base-dev qt6-websockets-dev qt6-scxml-dev qt6-tools-dev-tools qt6-l10n-tools libgl1-mesa-dev \
    libindi-dev libstellarsolver-dev libnova-dev libgsl-dev wcslib-dev libcfitsio-dev \
    libavahi-client-dev libavahi-common-dev \
    zlib1g-dev libeigen3-dev libraw-dev libsecret-1-dev libopencv-dev \
    extra-cmake-modules

# Fail early if the PPA did not provide what we need.
INDI_VERSION=$(dpkg-query -W -f='${Version}' libindi-dev)
if ! dpkg --compare-versions "${INDI_VERSION}" ge "2.0~"; then
    echo "ERROR: libindi-dev ${INDI_VERSION} is older than 2.0 - PPA issue?" >&2
    exit 1
fi

mkdir -p build media
cd build

# RelWithDebInfo always: CMakeLists.txt's own extract_debug_symbols target
# (gated on this build type) splits each binary's debug info into a
# build-id-keyed .debug file for the separate ostserver-dbgsym package
# (DebianPackage.cmake's "Debug" component) instead of keeping it in the
# normal packages - every build gets a matching debug-symbols package
# alongside it, no diagnostic-only opt-in needed.
cmake .. \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_INSTALL_PREFIX=/usr
make -j$(nproc)
cpack -G DEB
cd ..

DEB_RUNTIME=$(ls build/ostserver_*.deb | head -1)
DEB_DEV=$(ls build/ostserver-dev_*.deb | head -1)
DEB_COMPLETE=$(ls build/ostserver-complete_*.deb | head -1)
DEB_DBGSYM=$(ls build/ostserver-dbgsym_*.deb | head -1)
echo "Packages built: ${DEB_RUNTIME}  ${DEB_DEV}  ${DEB_COMPLETE}  ${DEB_DBGSYM}"
cp "${DEB_RUNTIME}" "./${DEB_FILE_LATEST}"
cp "${DEB_RUNTIME}" "./${DEB_FILE_TAG}"
cp "${DEB_DEV}" "./${DEB_FILE_DEV_LATEST}"
cp "${DEB_DEV}" "./${DEB_FILE_DEV_TAG}"
cp "${DEB_COMPLETE}" "./${DEB_FILE_COMPLETE_LATEST}"
cp "${DEB_COMPLETE}" "./${DEB_FILE_COMPLETE_TAG}"
cp "${DEB_DBGSYM}" "./${DEB_FILE_DBGSYM_LATEST}"
cp "${DEB_DBGSYM}" "./${DEB_FILE_DBGSYM_TAG}"

echo "Build complete: ${DEB_RUNTIME}  ${DEB_DEV}  ${DEB_COMPLETE}  ${DEB_DBGSYM}"
