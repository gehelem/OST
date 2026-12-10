#!/bin/bash
#
# CI - Arch Linux package build (issue #230)
#
# Builds straight from this checkout (not a downloaded tarball) - same
# reasoning as CI-build-rpm.sh building directly with cmake/cpack
# instead of going through a separately maintained spec file. The
# committed arch/PKGBUILD (the one published on AUR) stays a normal,
# tag-pinned package; this script only overrides pkgver + blanks out
# `source` for this one build, it never touches the committed file.
#
set -e

# Build dependencies are baked into $CI_REGISTRY_IMAGE/ci-build:arch
# (CI/Dockerfile.build.arch) - nothing to install here (issue #364).

# makepkg refuses to run as root (by design) - throwaway build user.
useradd -m builder

# Version string computed the same way DebianPackage.cmake derives
# OST_UPSTREAM_VERSION, so the Arch "latest" artifact's version lines up
# with the Debian one for the same commit. pacman pkgver only allows
# [a-zA-Z0-9._] - no "+" or "-", hence ".r<n>.<sha>" instead of
# "+git<n>.g<sha>".
if GIT_DESCRIBE=$(git describe --tags --long --match "[0-9]*" 2>/dev/null) \
   && [[ "${GIT_DESCRIBE}" =~ ^([0-9]+\.[0-9]+\.[0-9]+)-([0-9]+)-g([0-9a-f]+)$ ]]; then
    TAG="${BASH_REMATCH[1]}"
    COMMITS="${BASH_REMATCH[2]}"
    SHA="${BASH_REMATCH[3]}"
    if [ "${COMMITS}" = "0" ]; then
        PKGVER="${TAG}"
    else
        PKGVER="${TAG}.r${COMMITS}.${SHA}"
    fi
else
    PKGVER="0.0.0.r$(git rev-list --count HEAD).g$(git rev-parse --short HEAD)"
fi
echo "Computed pkgver: ${PKGVER}"

# Lay out a local-source build: PKGBUILD's build() does
# `cmake -S "${pkgbase}-${pkgver}"` relative to $srcdir, which makepkg
# always sets to "<PKGBUILD dir>/src/" - even with source=() empty,
# confirmed from the actual build log ("source directory .../src/...
# does not exist"), not the PKGBUILD's own directory as first assumed.
BUILD_DIR=/tmp/build
mkdir -p "${BUILD_DIR}/src/ostserver-${PKGVER}"
cp -a . "${BUILD_DIR}/src/ostserver-${PKGVER}/"
sed \
    -e "s/^pkgver=.*/pkgver=${PKGVER}/" \
    -e "s/^source=.*/source=()/" \
    arch/PKGBUILD > "${BUILD_DIR}/PKGBUILD"
cp arch/ostserver.install arch/ostserver-complete.install "${BUILD_DIR}/"

# Pin the runtime deps whose soname Arch's rolling repos can break under
# this one build (issue #289 - confirmed: an opencv update after this
# .pkg.tar.zst was built and published left it unable to find
# libopencv_imgproc.so.501 at startup, since the committed PKGBUILD's
# depends=('opencv') is satisfied by whatever version pacman has *now*,
# not the one this binary actually links against). The committed
# arch/PKGBUILD itself (the AUR package) stays unversioned on purpose -
# an AUR install always rebuilds from source against whatever is
# actually present, so pinning there would only make installs fail for
# no reason. This generic-package-registry artifact has no such luck:
# pin each one to the exact version this build container has right now,
# appended after the sourced file so it overrides the array above.
# stellarsolver is here too: ostsolverhost links it directly (issue #259
# moved that link out of every other binary, not out of this one).
ABI_SENSITIVE_DEPS=(libnova gsl wcslib cfitsio avahi libsecret opencv libraw libindi stellarsolver)
{
    echo "_depends_common=("
    echo "    'qt6-base' 'qt6-websockets' 'qt6-scxml'"
    for pkg in "${ABI_SENSITIVE_DEPS[@]}"; do
        ver=$(pacman -Q "${pkg}" | awk '{print $2}')
        echo "    '${pkg}=${ver}'"
    done
    echo ")"
} >> "${BUILD_DIR}/PKGBUILD"

chown -R builder:builder "${BUILD_DIR}"
cd "${BUILD_DIR}"
su builder -c "makepkg --noconfirm --skipinteg"

PKG_OSTSERVER=$(ls ostserver-*-x86_64.pkg.tar.zst | grep -v -e dev -e complete | head -1)
PKG_DEV=$(ls ostserver-dev-*-x86_64.pkg.tar.zst | head -1)
PKG_COMPLETE=$(ls ostserver-complete-*-x86_64.pkg.tar.zst | head -1)
echo "Packages built: ${PKG_OSTSERVER}  ${PKG_DEV}  ${PKG_COMPLETE}"

cp "${PKG_OSTSERVER}" "${CI_PROJECT_DIR}/${PKG_FILE_LATEST}"
cp "${PKG_DEV}"       "${CI_PROJECT_DIR}/${PKG_FILE_DEV_LATEST}"
cp "${PKG_COMPLETE}"  "${CI_PROJECT_DIR}/${PKG_FILE_COMPLETE_LATEST}"
if [ -n "${CI_COMMIT_TAG}" ]; then
    cp "${PKG_OSTSERVER}" "${CI_PROJECT_DIR}/${PKG_FILE_TAG}"
    cp "${PKG_DEV}"       "${CI_PROJECT_DIR}/${PKG_FILE_DEV_TAG}"
    cp "${PKG_COMPLETE}"  "${CI_PROJECT_DIR}/${PKG_FILE_COMPLETE_TAG}"
fi

echo "Build complete: ${PKG_OSTSERVER}  ${PKG_DEV}  ${PKG_COMPLETE}"
