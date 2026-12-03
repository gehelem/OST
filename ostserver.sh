#!/bin/bash
#
# This is the file to keep/bookmark - it never installs anything
# itself. Its only job is to fetch the current installer from the
# project's main branch into a throwaway temp file and run that, every
# time, instead of relying on a local copy that could quietly fall
# behind the project's own fixes (nginx/systemd drop-ins, new distro
# support...). All real install/update logic lives in
# ostserver-installer.sh, re-downloaded fresh on every run.
set -e

INSTALLER_URL="https://gitlab.ostserver.fr/ost/ostserver/-/raw/main/ostserver-installer.sh"
INSTALLER_FILE="$(mktemp -t ostserver-installer.XXXXXX.sh)"
trap 'rm -f "${INSTALLER_FILE}"' EXIT

# wget, not curl: this has to run on a bare system before install_prereqs
# has had any chance to add anything, and wget is the one of the two
# every supported distro here ships with by default (see ensure_curl()
# in the installer itself).
wget -q --output-document="${INSTALLER_FILE}" "${INSTALLER_URL}"
chmod +x "${INSTALLER_FILE}"
exec "${INSTALLER_FILE}" "$@"
