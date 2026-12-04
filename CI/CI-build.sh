#!/bin/bash
#
# CI - build job
#
# The build environment (toolchain, Qt6, INDI/XISF/GSC) is pre-baked in the
# image $CI_REGISTRY_IMAGE/ci-build:<series>, built from CI/Dockerfile.build by
# CI/ci-images.yml. Nothing is installed here anymore.
#
set -e

# Fail early if the image is stale / missing INDI.
INDI_VERSION=$(dpkg-query -W -f='${Version}' libindi-dev)
if ! dpkg --compare-versions "${INDI_VERSION}" ge "2.0~"; then
    echo "ERROR: libindi-dev ${INDI_VERSION} is older than 2.0 - CI image out of date?" >&2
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
