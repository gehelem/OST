#!/bin/bash
#
# Interactive install/update wizard for ostserver - "here's what we
# found, here's what we can do, what do you want". Replaces the 3
# separate per-distro scripts (install-latest-complete{,-arch,-fedora}.sh,
# now kept only as -deprecated.sh pointers) with a single menu-driven
# entry point: detects the distro/arch, offers only the package
# sources that actually exist for it, lets the user pick how much to
# install, then remembers that choice in /etc/ost/ost-install.conf so a
# second run becomes an update instead of asking everything again.
#
# Supported systems only (anything else exits with a clear message):
#   - Ubuntu 24.04 amd64          -> our GitLab packages only
#   - Ubuntu 26.04 amd64          -> our GitLab packages OR the Launchpad PPA
#   - Ubuntu 26.04 arm64 (Pi)     -> Launchpad PPA only (no arm64 .deb published)
#   - Fedora amd64                -> our GitLab packages only
#   - Arch amd64                  -> our GitLab packages only
#
# Package channels (never "nightly" - that one is CI-only, a dev build
# from an arbitrary branch must never be offered to an end user):
#   - GitLab source:    "latest" (rolling) or a specific released
#                        version, listed from the project's own tags
#   - Launchpad source: "ostserver" (stable, ppa:gehelem/ostserver) or
#                        "ostserver-daily" (ppa:gehelem/ostserver-daily)
set -e

GITLAB_API="https://gitlab.ostserver.fr/api/v4/projects/1"
GENERIC_REGISTRY="${GITLAB_API}/packages/generic"
STATE_DIR="/etc/ost"
STATE_FILE="${STATE_DIR}/ost-install.conf"

# Passed through to the package postinst so it configures the service
# for the real user, not "root" - see cmake/cpack/postinst's own
# comment on why $SUDO_USER alone is not reliable here.
export OST_INSTALL_USER="$(id -un)"

# ---------------------------------------------------------------------
# whiptail helpers - thin wrappers so the rest of the script reads as
# "ask this, get that" instead of repeating the 3>&1 1>&2 2>&3 dance
# everywhere. All of them exit the script if the user cancels/escapes
# (Cancel during setup has no sane partial state to fall back to).
# ---------------------------------------------------------------------
wt_msg() { whiptail --title "ostserver setup" --msgbox "$1" 20 78; }

wt_yesno() { whiptail --title "ostserver setup" --yesno "$1" 12 78; }

# wt_menu <prompt> <tag1> <item1> [<tag2> <item2> ...] -> prints chosen tag
wt_menu() {
    local prompt="$1"; shift
    whiptail --title "ostserver setup" --menu "$prompt" 20 78 10 "$@" 3>&1 1>&2 2>&3 \
        || { echo "Cancelled." >&2; exit 1; }
}

# wt_checklist <prompt> <tag1> <item1> <ON|OFF> [...] -> prints chosen tags
wt_checklist() {
    local prompt="$1"; shift
    whiptail --title "ostserver setup" --checklist "$prompt" 20 78 10 "$@" 3>&1 1>&2 2>&3 \
        || { echo "Cancelled." >&2; exit 1; }
}

# ---------------------------------------------------------------------
# Detection
# ---------------------------------------------------------------------
detect_os()
{
    . /etc/os-release
    OS_ID="${ID}"
    OS_VERSION_ID="${VERSION_ID}"

    case "$(uname -m)" in
        x86_64)  ARCH="amd64" ;;
        aarch64) ARCH="arm64" ;;
        *)       ARCH="$(uname -m)" ;;
    esac
}

# Sets SUPPORT_LEVEL to one of: gitlab-only, ppa-or-gitlab, ppa-only, unsupported
check_supported_matrix()
{
    SUPPORT_LEVEL="unsupported"
    case "${OS_ID}:${OS_VERSION_ID}:${ARCH}" in
        ubuntu:24.04:amd64) SUPPORT_LEVEL="gitlab-only" ;;
        ubuntu:26.04:amd64) SUPPORT_LEVEL="ppa-or-gitlab" ;;
        ubuntu:26.04:arm64) SUPPORT_LEVEL="ppa-only" ;;
        fedora:*:amd64)     SUPPORT_LEVEL="gitlab-only" ;;
        arch:*:amd64)       SUPPORT_LEVEL="gitlab-only" ;;
    esac

    if [ "${SUPPORT_LEVEL}" = "unsupported" ]; then
        echo "This installer only supports Ubuntu 24.04/26.04 (amd64), Ubuntu 26.04 (arm64/Raspberry Pi), Fedora (amd64) and Arch (amd64)." >&2
        echo "Detected: ${OS_ID} ${OS_VERSION_ID} (${ARCH})." >&2
        exit 1
    fi
}

ensure_whiptail()
{
    command -v whiptail >/dev/null 2>&1 && return 0
    case "${OS_ID}" in
        ubuntu) sudo apt-get update -qq && sudo apt-get install -y whiptail ;;
        fedora) sudo dnf install -y newt ;;
        arch)   sudo pacman -S --needed --noconfirm libnewt ;;
    esac
}

# curl is needed up front for the GitLab tag listing (choose_source_and_
# channel, before install_prereqs ever runs) - not guaranteed present on
# a minimal cloud/server image, unlike wget which every distro here
# tends to ship by default.
ensure_curl()
{
    command -v curl >/dev/null 2>&1 && return 0
    case "${OS_ID}" in
        ubuntu) sudo apt-get update -qq && sudo apt-get install -y curl ;;
        fedora) sudo dnf install -y curl ;;
        arch)   sudo pacman -S --needed --noconfirm curl ;;
    esac
}

# ---------------------------------------------------------------------
# Preflight: STATE_FILE missing only ever means "this script hasn't set
# anything up" - it says nothing about the machine itself. A manual
# install done before this script existed, or a machine already doing
# something else with nginx/port 80, is invisible to it otherwise.
# Warns, never blocks - nothing is touched here, the user decides how
# to proceed with what's actually asked next.
# ---------------------------------------------------------------------
is_ostserver_already_installed()
{
    case "${OS_ID}" in
        ubuntu) dpkg -s ostserver >/dev/null 2>&1 || dpkg -s ostserver-complete >/dev/null 2>&1 ;;
        fedora) rpm -q ostserver >/dev/null 2>&1 || rpm -q ostserver-complete >/dev/null 2>&1 ;;
        arch)   pacman -Qi ostserver >/dev/null 2>&1 || pacman -Qi ostserver-complete >/dev/null 2>&1 ;;
    esac
}

is_nginx_already_installed()
{
    case "${OS_ID}" in
        ubuntu) dpkg -s nginx >/dev/null 2>&1 ;;
        fedora) rpm -q nginx >/dev/null 2>&1 ;;
        arch)   pacman -Qi nginx >/dev/null 2>&1 ;;
    esac
}

is_port80_in_use()
{
    command -v ss >/dev/null 2>&1 && ss -ltn 2>/dev/null | grep -q ':80 '
}

preflight_checks()
{
    local warnings=""

    if is_ostserver_already_installed; then
        warnings="${warnings}- ostserver (or ostserver-complete) is already installed on this machine, outside of this script (no previous run recorded here). Continuing will reinstall/upgrade it - your existing ~/.ost/ostserver.parms is not touched by that.\n\n"
    fi

    if is_nginx_already_installed; then
        warnings="${warnings}- nginx is already installed. The \"complete\" profile adds its own site alongside whatever nginx already serves - check for a conflict (default_server, same port) before confirming that profile.\n\n"
    fi

    if is_port80_in_use; then
        warnings="${warnings}- something is already listening on port 80. nginx (if this install adds it) may fail to start until that's freed.\n\n"
    fi

    # set -e note: this function's own return status is whatever its
    # last statement leaves behind - without the explicit "true" below,
    # the no-warnings case (the common one) would make this function
    # itself return failure, and since it's called as a bare statement
    # in do_fresh_install(), that silently killed the whole script right
    # after the very first dialog. Caught live on real Fedora hardware.
    if [ -n "${warnings}" ]; then
        wt_msg "Before we start, a couple of things worth knowing about this machine:\n\n${warnings}Nothing has been changed yet - this is only a heads-up."
    fi
    true
}

# ---------------------------------------------------------------------
# State file (drives update mode on a second run)
# ---------------------------------------------------------------------
save_state()
{
    sudo mkdir -p "${STATE_DIR}"
    cat <<EOF | sudo tee "${STATE_FILE}" >/dev/null
OS_ID=${OS_ID}
OS_VERSION_ID=${OS_VERSION_ID}
ARCH=${ARCH}
SOURCE=${SOURCE}
CHANNEL=${CHANNEL}
PACKAGE=${PACKAGE}
COMPONENTS="${COMPONENTS}"
EOF
}

load_state()
{
    # shellcheck disable=SC1090
    . "${STATE_FILE}"
}

has_component() { case " ${COMPONENTS} " in *" $1 "*) return 0 ;; *) return 1 ;; esac }

# ---------------------------------------------------------------------
# GitLab tag listing (anonymous, public project - no token needed, this
# script runs on a fresh end-user machine that has none). Capped at 15:
# plenty to pick a recent version from, never a wall of every release
# since day one.
# ---------------------------------------------------------------------
fetch_gitlab_tags()
{
    curl -fsS "${GITLAB_API}/repository/tags?per_page=15&order_by=updated&sort=desc" 2>/dev/null \
        | grep -o '"name":"[^"]*"' | sed 's/"name":"\(.*\)"/\1/'
}

# ---------------------------------------------------------------------
# Source + channel selection
# ---------------------------------------------------------------------
choose_source_and_channel()
{
    case "${SUPPORT_LEVEL}" in
        gitlab-only)
            SOURCE="gitlab"
            ;;
        ppa-only)
            SOURCE="ppa"
            ;;
        ppa-or-gitlab)
            SOURCE=$(wt_menu "Where should the ostserver package come from?" \
                gitlab "GitLab registry (our own .deb, manual updates via this script)" \
                ppa    "Launchpad PPA (apt-managed, auto-updates with apt upgrade)")
            ;;
    esac

    if [ "${SOURCE}" = "gitlab" ]; then
        local choice
        choice=$(wt_menu "Which version?" \
            latest "Latest (rolling release, recommended)" \
            pick   "Pick a specific released version")
        if [ "${choice}" = "pick" ]; then
            local tags menu_args=()
            tags=$(fetch_gitlab_tags)
            if [ -z "${tags}" ]; then
                wt_msg "Could not reach the GitLab tag list - falling back to latest."
                CHANNEL="latest"
            else
                while IFS= read -r t; do
                    menu_args+=("$t" "version $t")
                done <<< "${tags}"
                CHANNEL=$(wt_menu "Pick a version:" "${menu_args[@]}")
            fi
        else
            CHANNEL="latest"
        fi
    else
        CHANNEL=$(wt_menu "Which Launchpad channel?" \
            ostserver       "Stable (ppa:gehelem/ostserver)" \
            ostserver-daily "Daily builds (ppa:gehelem/ostserver-daily)")
    fi
}

# ---------------------------------------------------------------------
# Profile / components selection
# ---------------------------------------------------------------------
choose_profile()
{
    local profile
    profile=$(wt_menu "What do you want to install?" \
        complete "Complete: backend + web UI, service, docs, INDI drivers, astrometry indexes" \
        minimal  "Minimal: backend only (you already have a frontend/INDI/astrometry set up)" \
        custom   "Custom: pick components individually")

    case "${profile}" in
        complete)
            PACKAGE="ostserver-complete"
            COMPONENTS="indi-drivers astrometry documentation"
            [ "${OS_ID}" != "ubuntu" ] && COMPONENTS="${COMPONENTS} gsc"
            ;;
        minimal)
            PACKAGE="ostserver"
            COMPONENTS=""
            ;;
        custom)
            local items=(
                webui    "Web UI + nginx (installs ostserver-complete instead of ostserver)" ON
                indi-drivers "INDI 3rd-party drivers (most cameras/mounts need these)" ON
                astrometry   "Astrometry.net + base plate-solving indexes (~150 MB)" ON
                documentation "Documentation site (Hugo, served under /documentation/)" ON
            )
            if [ "${OS_ID}" != "ubuntu" ]; then
                items+=(gsc "gsc (feeds INDI's CCD/Guide simulator - optional)" OFF)
            fi
            COMPONENTS=$(wt_checklist "Choose what to install:" "${items[@]}")
            COMPONENTS="${COMPONENTS//\"/}"
            if has_component "webui"; then
                PACKAGE="ostserver-complete"
            else
                PACKAGE="ostserver"
            fi
            ;;
    esac
}

# ---------------------------------------------------------------------
# Package filename helpers - same naming convention as
# CI/CI-upload-release-*.sh and PACKAGE_REGISTRY_* in .gitlab-ci.yml.
# ---------------------------------------------------------------------
gitlab_suffix()
{
    case "${OS_ID}:${OS_VERSION_ID}" in
        ubuntu:24.04) echo "2404_amd64.deb" ;;
        ubuntu:26.04) echo "2604_amd64.deb" ;;
        fedora:*)     echo "fc_x86_64.rpm" ;;
        arch:*)       echo "arch_x86_64.pkg.tar.zst" ;;
    esac
}

download_gitlab_package()
{
    local pkg="$1" channel="$2"
    local file="${pkg}_${channel}_$(gitlab_suffix)"
    local url="${GENERIC_REGISTRY}/${channel}/${channel}/${file}"

    # Every call site captures this function's output via $(...) to get
    # the filename back - stdout has to carry that value and nothing
    # else. Our own status line goes to stderr for that reason (still
    # shows up live, just not captured) - but wget's own progress output
    # can't be trusted to stay off stdout too: confirmed live on real
    # Fedora hardware (wget2, Fedora's default wget provider since
    # Fedora 38) that it writes "Downloading/Saving/HTTP response"
    # straight to stdout, not stderr the way classic wget1 does. -q
    # silences it outright instead of guessing which stream it prefers -
    # our own line above already tells the user what's happening.
    echo "Downloading ${file}..." >&2
    if ! wget -q --output-document="${file}" "${url}"; then
        echo "ERROR: ${file} was not published for version '${channel}' - pick 'latest' or a more recent version." >&2
        exit 1
    fi
    echo "${file}"
}

install_package_file()
{
    local file="$1"
    case "${OS_ID}" in
        ubuntu) sudo apt update && sudo --preserve-env=OST_INSTALL_USER apt install -y "./${file}" ;;
        fedora) sudo dnf install -y "./${file}" ;;
        arch)   sudo pacman -U --noconfirm "./${file}" ;;
    esac
}

# ---------------------------------------------------------------------
# Per-distro prerequisites (INDI deps, universe/extra repos) - same
# packages the 3 original scripts installed, just not duplicated 3x.
# ---------------------------------------------------------------------
install_prereqs()
{
    case "${OS_ID}" in
        ubuntu)
            sudo apt-get update -qq
            sudo apt-get install -y wget software-properties-common
            # libindi1 has never shipped in Ubuntu's own archives - this
            # PPA is the only source, on every Ubuntu path (GitLab .deb
            # or Launchpad alike). Confirmed via the Launchpad API
            # (getPublishedBinaries) that it publishes libindi1 for
            # resolute/26.04 on both amd64 and arm64 - no gap on the Pi.
            sudo add-apt-repository -y ppa:mutlaqja/ppa
            sudo add-apt-repository -y universe
            sudo apt update
            # ostserver's own Depends only ever covers libindi1 (it
            # links against it, so dpkg's shlibs:Depends picks it up
            # automatically) - indiserver itself is a separate process
            # this execs, never linked against, so nothing ever pulls
            # in indi-bin (the package that actually provides it)
            # automatically. Without this, --indiserver=Y has nothing
            # to start on a genuinely fresh machine.
            sudo apt-get install -y indi-bin
            ;;
        fedora)
            sudo dnf install -y wget >/dev/null 2>&1 || true
            # Same reasoning as indi-bin above, Fedora side: the RPM's
            # own auto-detected Requires doesn't reliably pull libindi
            # in (confirmed in the old install-latest-complete-fedora.sh,
            # which always installed it alongside the package explicitly
            # for the same reason).
            sudo dnf install -y libindi >/dev/null 2>&1 || true
            ;;
        arch)
            sudo pacman -S --needed --noconfirm wget
            ;;
    esac
}

install_from_ppa()
{
    local ppa_name="$1" package="$2"
    sudo add-apt-repository -y "ppa:gehelem/${ppa_name}"
    sudo apt update
    sudo --preserve-env=OST_INSTALL_USER apt install -y "${package}"
}

# ---------------------------------------------------------------------
# Optional components - each one mirrors the exact logic already proven
# in install-latest-complete{,-arch,-fedora}.sh, just factored out so
# they can be called once instead of copy-pasted per distro.
# ---------------------------------------------------------------------
install_indi_drivers()
{
    case "${OS_ID}" in
        ubuntu)
            echo "Installing INDI 3rd-party drivers..."
            sudo apt install -y indi-3rdparty-libs indi-3rdparty-drivers
            ;;
        fedora|arch)
            # Unlike Ubuntu's indi-3rdparty-libs/indi-3rdparty-drivers
            # (real packages, confirmed - see documentation/content/
            # install/fresh.en.md), no equivalent bundle exists here:
            # the old per-distro scripts this one replaced never
            # attempted this either (see quick-arch.en.md/
            # quick-fedora.en.md, silent on third-party drivers) - Arch
            # has no such pacman package at all (AUR only, one driver
            # at a time), and no RPM Fusion/dnf equivalent name for
            # Fedora has actually been verified. Saying so beats
            # guessing a package name that fails or silently installs
            # nothing.
            # Already surfaced up front as a blocking dialog (see
            # do_fresh_install()) - this is just the same fact left in
            # the scrollback at the point it's actually relevant, in red
            # so it still stands out if someone's reading the log after
            # the fact rather than watching live.
            echo -e "\033[0;31mNo bundled third-party INDI drivers package exists for ${OS_ID} - install the ones you need individually (AUR for Arch, RPM Fusion/COPR for Fedora if available).\033[0m"
            ;;
    esac
}

install_astrometry_base()
{
    echo "Installing astrometry.net + base plate-solving indexes (wide field >5°, ~152 MB)..."
    case "${OS_ID}" in
        ubuntu) sudo apt install -y astrometry.net ;;
        fedora)
            # Fedora's astrometry RPM pulls in astrometry-data-4107-4119
            # (339 MB, confirmed live) as a dependency - a different,
            # older index series than the 4200-series this script fetches
            # itself for every distro alike, pure redundant weight.
            # --setopt=install_weak_deps=False should skip it if it's a
            # weak/Recommends dependency rather than a hard Requires -
            # not independently verified yet, Gilles is testing it live.
            sudo dnf install -y --setopt=install_weak_deps=False astrometry
            ;;
        arch)
            sudo pacman -S --needed --noconfirm libnewt base-devel git
            local dir; dir=$(mktemp -d)
            git clone "https://aur.archlinux.org/astrometry.net.git" "${dir}"
            (cd "${dir}" && makepkg -si --noconfirm)
            rm -rf "${dir}"
            ;;
    esac

    sudo mkdir -p /usr/share/astrometry
    for idx in 4208 4209 4210 4211 4212 4213 4214; do
        sudo wget -nc -q -P /usr/share/astrometry "http://data.astrometry.net/4200/index-${idx}.fits"
    done

    download_narrowfield_indexes
}

# Split in two on purpose (issue: a script that stops to ask a question
# every few minutes is painful to babysit) - choose_narrowfield_indexes()
# is the only part that talks to the user, called once up front
# alongside every other question; download_narrowfield_indexes() does
# the actual (possibly multi-GB, long-running) work later, silently,
# from SELECTED_INDEXES set by the choose step.
SELECTED_INDEXES=()
choose_narrowfield_indexes()
{
    local choices
    choices=$(whiptail --title "ostserver setup" \
        --checklist "Additional astrometry.net indexes (long focal length / small sensor).\nNothing pre-selected - these can be several GB each." \
        20 78 8 \
        "4207" "22'-30'    ~158 MB  (12 files)" OFF \
        "4206" "16'-22'    ~313 MB  (12 files)" OFF \
        "4205" "11'-16'    ~629 MB  (12 files)" OFF \
        "4204" " 8'-11'    ~1.2 GB  (48 files)" OFF \
        "4203" "5.6'-8'    ~2.5 GB  (48 files)" OFF \
        "4202" "4'-5.6'    ~4.7 GB  (48 files)" OFF \
        "4201" "2.8'-4'    ~8.6 GB  (48 files)" OFF \
        "4200" " 2'-2.8'   ~13.2 GB (48 files)" OFF \
        3>&1 1>&2 2>&3) || choices=""

    [ -z "${choices}" ] && { SELECTED_INDEXES=(); return; }
    eval "SELECTED_INDEXES=(${choices})"
}

download_narrowfield_indexes()
{
    if [ "${#SELECTED_INDEXES[@]}" -eq 0 ]; then
        echo "No additional index selected."
        return
    fi
    for idx in "${SELECTED_INDEXES[@]}"; do
        local last
        case "${idx}" in
            4200|4201|4202|4203|4204) last=47 ;;
            *)                        last=11 ;;
        esac
        echo "Downloading index-${idx} (tiles 00-${last})..."
        for i in $(seq -w 0 "${last}"); do
            sudo wget -nc -q -P /usr/share/astrometry "http://data.astrometry.net/4200/index-${idx}-${i}.fits"
        done
    done
}

install_documentation()
{
    local channel="$1"
    local doc_file="documentation_${channel}.tar.gz"
    local doc_url="${GENERIC_REGISTRY}/${channel}/${channel}/${doc_file}"
    local doc_dest="/var/www/pilost/documentation"

    echo "Downloading ${doc_file}..."
    if wget --output-document="${doc_file}" "${doc_url}" 2>/dev/null; then
        sudo mkdir -p "${doc_dest}"
        sudo tar -xzf "${doc_file}" -C "${doc_dest}"
    else
        echo "Documentation not published for '${channel}', skipping."
    fi
}

install_gsc()
{
    # No official Arch/Fedora package works under modern toolchains -
    # our own prebuilt one instead (same upstream source, issue #230
    # follow-up). Ubuntu gets it from the regular apt repos alongside
    # the other INDI packages, no special handling needed.
    local pkg suffix
    case "${OS_ID}" in
        fedora) pkg="gsc_fc_x86_64.rpm" ;;
        arch)   pkg="gsc_arch_x86_64.pkg.tar.zst" ;;
        *)      return ;;
    esac
    echo "Installing gsc..."
    wget --output-document="${pkg}" "${GENERIC_REGISTRY}/gsc/1.2/${pkg}"
    case "${OS_ID}" in
        fedora) sudo dnf install -y "./${pkg}" ;;
        arch)   sudo pacman -U --noconfirm "./${pkg}" ;;
    esac
    sudo systemctl restart ostserver.service 2>/dev/null || true
}

# nginx wiring is only needed on Arch/Fedora - their packaging
# deliberately never enables the service or writes a live nginx config
# (both distros' own "hands-off" packaging convention), unlike the
# Debian/Ubuntu postinst which does this itself. Only relevant when the
# "webui" component (ostserver-complete) is actually installed.
wire_nginx_arch()
{
    echo "Enabling and starting ostserver..."
    sudo systemctl daemon-reload
    sudo systemctl enable --now ostserver.service

    echo "Wiring the real nginx config (the package only ships an example)..."
    sudo pacman -S --needed --noconfirm nginx
    local conf=/etc/nginx/nginx.conf
    if ! grep -q 'include /etc/nginx/conf\.d/\*\.conf;' "${conf}" 2>/dev/null; then
        sudo sed -i '/^http {/a\    include /etc/nginx/conf.d/*.conf;' "${conf}"
    fi
    sudo mkdir -p /etc/nginx/conf.d
    sudo cp /usr/share/doc/ostserver-complete/pilost.conf.example /etc/nginx/conf.d/pilost.conf
    sudo systemctl enable --now nginx.service
    sudo systemctl reload nginx.service
}

wire_nginx_fedora()
{
    echo "Enabling and starting ostserver..."
    sudo systemctl daemon-reload
    sudo systemctl enable --now ostserver.service

    echo "Wiring the real nginx config (the package only ships an example)..."
    sudo dnf install -y nginx
    # Fedora's stock nginx.conf has its own default "server_name _;"
    # block built directly into the main file - conf.d loads after it
    # and loses the "conflicting server name" fight otherwise. Brace-
    # counting awk: robust regardless of exact formatting, no-op if
    # already removed.
    sudo awk '
    /^[[:space:]]*server[[:space:]]*\{/ && !done {
        depth = 1; skip = 1; next
    }
    skip {
        if ($0 ~ /\{/) depth++
        if ($0 ~ /\}/) depth--
        if (depth == 0) { skip = 0; done = 1 }
        next
    }
    { print }
    ' /etc/nginx/nginx.conf > /tmp/nginx.conf.new
    sudo mv /tmp/nginx.conf.new /etc/nginx/nginx.conf
    sudo chown root:root /etc/nginx/nginx.conf
    sudo chmod 644 /etc/nginx/nginx.conf
    sudo restorecon -v /etc/nginx/nginx.conf

    sudo cp /usr/share/doc/ostserver-complete/pilost.conf.example /etc/nginx/conf.d/pilost.conf
    sudo restorecon -v /etc/nginx/conf.d/pilost.conf
    sudo systemctl enable --now nginx.service
    sudo systemctl reload nginx.service

    echo "Opening the web UI (80) and WebSocket (9624) ports in firewalld..."
    sudo firewall-cmd --add-port=80/tcp --add-port=9624/tcp --permanent
    sudo firewall-cmd --reload
}

print_summary()
{
    local this_machine
    this_machine="$(hostname -I 2>/dev/null | awk '{print $1}')"
    this_machine="${this_machine:-$(hostname)}"
    echo ""
    echo "Done."
    echo "Web UI: http://${this_machine}/"
    # Same set -e trap as preflight_checks() above: without the trailing
    # "true", a profile without the documentation component would make
    # this function - and whatever bare-called it last - return failure
    # and die silently right here.
    if has_component "documentation"; then
        echo "Documentation: http://${this_machine}/documentation/"
    fi
    true
}

# ---------------------------------------------------------------------
# Fresh install
# ---------------------------------------------------------------------
do_fresh_install()
{
    wt_msg "Detected: ${OS_ID} ${OS_VERSION_ID} (${ARCH}).\n\nNo previous run of this script found on this machine - let's set one up."
    preflight_checks

    # Every question up front, nothing left to ask once the actual
    # (possibly long-running) install work starts below.
    choose_source_and_channel
    choose_profile
    # Shown immediately, not buried 15 minutes into package manager
    # output once install_indi_drivers() actually runs - caught live
    # (Gilles: the warning only appeared after everything else had
    # already installed, easy to miss scrolling by).
    if [ "${OS_ID}" != "ubuntu" ] && has_component "indi-drivers"; then
        wt_msg "Heads up: no bundled third-party INDI drivers package exists for ${OS_ID}.\n\nYou'll need to install the ones you actually use individually (AUR for Arch, RPM Fusion/COPR for Fedora if available) - this script won't do it for you."
    fi
    has_component "astrometry" && choose_narrowfield_indexes

    install_prereqs

    if [ "${SOURCE}" = "gitlab" ]; then
        local file
        file=$(download_gitlab_package "${PACKAGE}" "${CHANNEL}")
        install_package_file "${file}"
    else
        install_from_ppa "${CHANNEL}" "${PACKAGE}"
    fi

    has_component "indi-drivers" && install_indi_drivers
    has_component "astrometry"   && install_astrometry_base
    has_component "documentation" && install_documentation "${CHANNEL}"
    has_component "gsc"          && install_gsc

    if [ "${PACKAGE}" = "ostserver-complete" ] && [ "${OS_ID}" != "ubuntu" ]; then
        case "${OS_ID}" in
            arch)   wire_nginx_arch ;;
            fedora) wire_nginx_fedora ;;
        esac
    fi

    save_state
    print_summary
}

# ---------------------------------------------------------------------
# Update: stay on whatever was installed the first time around, just
# refresh the package (and optionally top up astrometry indexes) -
# never re-ask the profile/component questions.
# ---------------------------------------------------------------------
do_update()
{
    load_state
    wt_msg "Existing ostserver install found:\n\nSource: ${SOURCE} (${CHANNEL})\nPackage: ${PACKAGE}\nComponents: ${COMPONENTS:-none}\n\nUpdating now."

    # Question up front, same reasoning as do_fresh_install(): nothing
    # left to ask once the actual update work starts below.
    local add_indexes="no"
    if wt_yesno "Add more astrometry.net indexes?"; then
        add_indexes="yes"
        choose_narrowfield_indexes
    fi

    install_prereqs

    if [ "${SOURCE}" = "gitlab" ]; then
        if [ "${CHANNEL}" = "latest" ]; then
            local file
            file=$(download_gitlab_package "${PACKAGE}" "${CHANNEL}")
            install_package_file "${file}"
        else
            wt_msg "You're pinned to version ${CHANNEL} - nothing to update there. Re-run with a fresh install if you want to switch versions."
        fi
    else
        # apt upgrade covers it - the package is already tracking
        # whichever PPA channel was added at install time.
        sudo apt update && sudo apt upgrade -y "${PACKAGE}"
    fi

    [ "${add_indexes}" = "yes" ] && download_narrowfield_indexes

    print_summary
}

main()
{
    detect_os
    check_supported_matrix
    ensure_whiptail
    ensure_curl

    if [ -f "${STATE_FILE}" ]; then
        do_update
    else
        do_fresh_install
    fi
}

main "$@"
