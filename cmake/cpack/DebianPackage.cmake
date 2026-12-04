# cmake/cpack/DebianPackage.cmake
# CPack Debian packaging configuration with dynamic versioning and changelog

# ---------------------------------------------------------------------------
# Version from git
# ---------------------------------------------------------------------------
# Strategy:
#   - Tagged commit (e.g. tag "0.0.2"):          version = 0.0.2-1
#   - N commits after tag (e.g. 0.0.2, +138):    version = 0.0.2+git138.gabcdef12-1
#   - No tags at all:                             version = 0.0.0+git.YYYYMMDD.gabcdef12-1

find_package(Git QUIET)

set(OST_DEBIAN_REVISION "1")  # Increment when re-packaging same upstream version

if(Git_FOUND)
    # git describe --tags --long --match "v*" or plain numeric tags
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --long --match "[0-9]*"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _GIT_DESCRIBE
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    if(_GIT_DESCRIBE MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)-([0-9]+)-g([0-9a-f]+)$")
        set(_TAG_VERSION   "${CMAKE_MATCH_1}")
        set(_COMMITS_SINCE "${CMAKE_MATCH_2}")
        set(_GIT_SHA       "${CMAKE_MATCH_3}")

        if(_COMMITS_SINCE STREQUAL "0")
            # Exactly on a tag
            set(OST_UPSTREAM_VERSION "${_TAG_VERSION}")
        else()
            # Commits after a tag → pre-release / snapshot
            set(OST_UPSTREAM_VERSION "${_TAG_VERSION}+git${_COMMITS_SINCE}.g${_GIT_SHA}")
        endif()
    else()
        # No version tag found — use date + sha
        execute_process(
            COMMAND ${GIT_EXECUTABLE} log -1 --format=%cd --date=format:%Y%m%d
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE _GIT_DATE
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        execute_process(
            COMMAND ${GIT_EXECUTABLE} log -1 --format=%h
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE _GIT_SHA
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        set(OST_UPSTREAM_VERSION "0.0.0+git.${_GIT_DATE}.g${_GIT_SHA}")
    endif()
else()
    set(OST_UPSTREAM_VERSION "0.0.0")
endif()

set(OST_DEBIAN_VERSION "${OST_UPSTREAM_VERSION}-${OST_DEBIAN_REVISION}")

message(STATUS "Package version: ${OST_DEBIAN_VERSION}")

# ---------------------------------------------------------------------------
# Changelog generation
# ---------------------------------------------------------------------------
# Generates a Debian-compliant changelog from git log at build time.
# Each git tag becomes a changelog entry; commits between tags are listed.

set(OST_CHANGELOG_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/GenerateChangelog.cmake")
set(OST_CHANGELOG_OUT    "${CMAKE_BINARY_DIR}/changelog.Debian")
set(OST_CHANGELOG_GZ     "${CMAKE_BINARY_DIR}/changelog.Debian.gz")

add_custom_command(
    OUTPUT "${OST_CHANGELOG_GZ}"
    COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DPACKAGE_NAME=ostserver
        -DMAINTAINER_NAME="gilles"
        -DMAINTAINER_EMAIL="gilles@joag.fr"
        -DOUTPUT_FILE=${OST_CHANGELOG_OUT}
        -P "${OST_CHANGELOG_SCRIPT}"
    COMMAND gzip -9 -n -f "${OST_CHANGELOG_OUT}"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    COMMENT "Generating Debian changelog from git log"
    VERBATIM
)
add_custom_target(debian_changelog ALL DEPENDS "${OST_CHANGELOG_GZ}")
add_dependencies(ostserver debian_changelog)

install(
    FILES "${OST_CHANGELOG_GZ}"
    DESTINATION "share/doc/ostserver"
    COMPONENT Runtime
)

# ---------------------------------------------------------------------------
# CPack / DEB configuration
# ---------------------------------------------------------------------------
set(CPACK_GENERATOR "DEB")

# Debug info is split out and stripped by CMakeLists.txt's own
# extract_debug_symbols target (RelWithDebInfo builds only, see its own
# comment) with the matching .gnu_debuglink wired in - letting CPack
# strip again on top would be at best redundant, at worst destructive
# for the "Debug" component below (its whole content IS debug info).
set(CPACK_STRIP_FILES FALSE)

# Component-based packaging: one .deb per component
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL Runtime Development Complete)
if(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    list(APPEND CPACK_COMPONENTS_ALL Debug)
endif()

# Global package metadata
set(CPACK_PACKAGE_VERSION     "${OST_UPSTREAM_VERSION}")
set(CPACK_PACKAGE_RELEASE     "${OST_DEBIAN_REVISION}")
set(CPACK_PACKAGE_CONTACT     "gilles <gilles@joag.fr>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/gehelem/OST")

# ---------------------------------------------------------------------------
# ostserver  (Runtime component)
# ---------------------------------------------------------------------------
set(CPACK_DEBIAN_RUNTIME_PACKAGE_NAME    "ostserver")
set(CPACK_DEBIAN_RUNTIME_FILE_NAME
    "ostserver_${OST_DEBIAN_VERSION}_${CMAKE_SYSTEM_PROCESSOR}.deb")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_SECTION   "science")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_PRIORITY  "optional")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_MAINTAINER "gilles <gilles@joag.fr>")
set(CPACK_DEBIAN_RUNTIME_DESCRIPTION
    "Observatoire Sans Tête\n Light and headless astrophotography automation tool")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_SHLIBDEPS ON)
# shlibdeps auto-detects shared library deps from ELF NEEDED entries, using
# the build platform's package database — correct names regardless of Ubuntu version.
# Only add what shlibdeps cannot detect: Qt SQL plugins are loaded at runtime
# via Qt's plugin mechanism and have no ELF NEEDED entry in the binary; gsc
# (Guide Star Catalog query tool) is invoked as an external subprocess, same
# as the INDI driver binaries, not linked - no ELF NEEDED entry either;
# avahi-daemon is the running service our avahi-client linkage talks to
# over D-Bus to publish mDNS discovery - shlibdeps only ever pulls in the
# client library package (libavahi-client3), never the separate daemon
# package, since nothing links against it directly. zip is invoked as an
# external subprocess too, for the webroot export feature.
set(CPACK_DEBIAN_RUNTIME_PACKAGE_DEPENDS "libqt6sql6-sqlite, gsc, avahi-daemon, zip")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_CONTROL_EXTRA
    "${CMAKE_CURRENT_LIST_DIR}/postinst"
    "${CMAKE_CURRENT_LIST_DIR}/prerm")

# ---------------------------------------------------------------------------
# ostserver-dev  (Development component)
# ---------------------------------------------------------------------------
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_NAME    "ostserver-dev")
set(CPACK_DEBIAN_DEVELOPMENT_FILE_NAME
    "ostserver-dev_${OST_DEBIAN_VERSION}_${CMAKE_SYSTEM_PROCESSOR}.deb")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_SECTION   "libdevel")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_PRIORITY  "optional")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_MAINTAINER "gilles <gilles@joag.fr>")
set(CPACK_DEBIAN_DEVELOPMENT_DESCRIPTION
    "Observatoire Sans Tête - development headers\n Headers for building OST modules")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_DEPENDS
    "ostserver (= ${OST_UPSTREAM_VERSION})")

# ---------------------------------------------------------------------------
# ostserver-complete  (Complete component - issue #229)
# ---------------------------------------------------------------------------
# Beginner-friendly, self-contained alternative to "ostserver": the exact
# same compiled binaries (installed a second time under this component,
# see CMakeLists.txt's own OST_RUNTIME_TARGETS) + front/'s static files
# (install()ed from cmake/Frontend.cmake's own frontend_www output) + a
# postinst that wires nginx. A single `apt install ./ostserver-complete.deb`
# gets a working system - nginx resolves from the standard distro archives,
# libindi1/gsc still need ppa:mutlaqja/ppa (confirmed 2026-10, see
# install-latest-complete.sh, which adds it) - so this is deliberately
# Conflicts/Replaces "ostserver", NOT Depends: a dependency would force
# downloading/installing two separate custom .deb files to get anything
# working, defeating the entire point (Gilles, 2026-10 packaging
# discussion: "le débutant aura toujours deux paquets a telecharger").
# The two packages install the same files under the same paths (binary,
# systemd unit) by design and can never coexist on one system.
set(CPACK_DEBIAN_COMPLETE_PACKAGE_NAME    "ostserver-complete")
set(CPACK_DEBIAN_COMPLETE_FILE_NAME
    "ostserver-complete_${OST_DEBIAN_VERSION}_${CMAKE_SYSTEM_PROCESSOR}.deb")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_SECTION   "science")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_PRIORITY  "optional")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_MAINTAINER "gilles <gilles@joag.fr>")
set(CPACK_DEBIAN_COMPLETE_DESCRIPTION
    "Observatoire Sans Tête - all-in-one\n Backend + web UI + nginx, ready to use after a single install")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_COMPLETE_PACKAGE_DEPENDS "libqt6sql6-sqlite, gsc, nginx, avahi-daemon, zip")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_CONFLICTS "ostserver")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_REPLACES  "ostserver")
set(CPACK_DEBIAN_COMPLETE_PACKAGE_CONTROL_EXTRA
    "${CMAKE_CURRENT_LIST_DIR}/complete/postinst"
    "${CMAKE_CURRENT_LIST_DIR}/complete/prerm")

# ---------------------------------------------------------------------------
# ostserver-dbgsym  (Debug component - RelWithDebInfo builds only)
# ---------------------------------------------------------------------------
# The .build-id-keyed .debug files CMakeLists.txt's own extract_debug_symbols
# target produces - no formal Depends: gdb/coredumpctl match a coredump to
# these by build-id alone, regardless of which of ostserver/ostserver-complete
# is actually installed (same binaries, same build-id, either way).
if(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    install(
        DIRECTORY "${OST_DEBUG_ROOT}/usr/lib/debug/"
        DESTINATION "/usr/lib/debug"
        COMPONENT Debug
    )
    set(CPACK_DEBIAN_DEBUG_PACKAGE_NAME    "ostserver-dbgsym")
    set(CPACK_DEBIAN_DEBUG_FILE_NAME
        "ostserver-dbgsym_${OST_DEBIAN_VERSION}_${CMAKE_SYSTEM_PROCESSOR}.deb")
    set(CPACK_DEBIAN_DEBUG_PACKAGE_SECTION   "debug")
    set(CPACK_DEBIAN_DEBUG_PACKAGE_PRIORITY  "optional")
    set(CPACK_DEBIAN_DEBUG_PACKAGE_MAINTAINER "gilles <gilles@joag.fr>")
    set(CPACK_DEBIAN_DEBUG_DESCRIPTION
        "Observatoire Sans Tête - debug symbols\n Split-out debug info for ostserver/ostserver-complete, for a symbolized coredump backtrace")
endif()

# include(CPack) is deferred to CMakeLists.txt, after RpmPackage.cmake
# also had a chance to set its own CPACK_RPM_* variables (issue #230) -
# it only needs to run once, with every generator's variables already
# in place; CPack reads only the namespace matching whichever
# generator `cpack -G <DEB|RPM>` is actually invoked with.
