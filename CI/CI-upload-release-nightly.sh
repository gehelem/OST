#!/bin/bash
#
# CI - Upload + Release - Nightly
#
set -e
apk add curl
echo "delete previous"
curl --request DELETE --header "JOB-TOKEN: ${CI_JOB_TOKEN}" "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/releases/nightly" || true

# The build jobs' own file names still say "latest" (shared variables with
# release-job-latest, which republishes a tag's own build under that name
# - see CI-upload-release-tag-as-latest.sh). Renamed here instead, once,
# at upload time, so what actually shows up on the nightly release page
# says "nightly" rather than "latest" - the tip of main must never look
# like a deliberately tagged release.
rename_nightly() { echo "${1/latest/nightly}"; }

echo "upload packages"
[ -f ostserver_latest_2404_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_2404_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2404_amd64.deb)"
[ -f ostserver_latest_2204_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_2204_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2204_amd64.deb)"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2604_amd64.deb)"
# ostserver-dev - headers consumers like ost/ostmodules build against -
# was only ever a build-job artifact before, never actually published.
[ -f ostserver-dev_latest_2404_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_2404_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2404_amd64.deb)"
[ -f ostserver-dev_latest_2204_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_2204_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2204_amd64.deb)"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2604_amd64.deb)"
[ -f ostserver-complete_latest_2404_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_2404_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2404_amd64.deb)"
[ -f ostserver-complete_latest_2204_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_2204_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2204_amd64.deb)"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2604_amd64.deb)"
# ostserver-dbgsym - split debug symbols (RelWithDebInfo build, see
# CMakeLists.txt's own extract_debug_symbols target), for a symbolized
# coredump backtrace on a deployed crash.
[ -f ostserver-dbgsym_latest_2404_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dbgsym_latest_2404_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2404_amd64.deb)"
[ -f ostserver-dbgsym_latest_2204_amd64.deb ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dbgsym_latest_2204_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2204_amd64.deb)"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dbgsym_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2604_amd64.deb)"
[ -f ostserver_latest_fc_x86_64.rpm ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_fc_x86_64.rpm "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_fc_x86_64.rpm)"
[ -f ostserver-devel_latest_fc_x86_64.rpm ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-devel_latest_fc_x86_64.rpm "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-devel_latest_fc_x86_64.rpm)"
[ -f ostserver-complete_latest_fc_x86_64.rpm ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_fc_x86_64.rpm "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_fc_x86_64.rpm)"
[ -f ostserver_latest_arch_x86_64.pkg.tar.zst ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_arch_x86_64.pkg.tar.zst "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_arch_x86_64.pkg.tar.zst)"
[ -f ostserver-dev_latest_arch_x86_64.pkg.tar.zst ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_arch_x86_64.pkg.tar.zst "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_arch_x86_64.pkg.tar.zst)"
[ -f ostserver-complete_latest_arch_x86_64.pkg.tar.zst ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_arch_x86_64.pkg.tar.zst "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_arch_x86_64.pkg.tar.zst)"
[ -f documentation/${DOC_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file documentation/${DOC_FILE_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${DOC_FILE_LATEST})"
# Only built on a push to main (CI/android.yml's own rules - never during
# an MR, so this is routinely absent on an MR's own release-job-nightly
# run), same [ -f ... ] guard as every other optional asset above.
[ -f ${APK_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ${APK_FILE_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${APK_FILE_LATEST})"
[ -f front/${WWW_ZIP_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file front/${WWW_ZIP_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${WWW_ZIP_LATEST})"
echo "create release"
ASSETS="--assets-link {\"name\":\"$(rename_nightly ostserver_latest_2604_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2604_amd64.deb)\"}"
[ -f ostserver_latest_2404_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver_latest_2404_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2404_amd64.deb)\"}"
[ -f ostserver_latest_2204_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver_latest_2204_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_2204_amd64.deb)\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dev_latest_2604_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2604_amd64.deb)\"}"
[ -f ostserver-dev_latest_2404_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dev_latest_2404_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2404_amd64.deb)\"}"
[ -f ostserver-dev_latest_2204_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dev_latest_2204_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_2204_amd64.deb)\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-complete_latest_2604_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2604_amd64.deb)\"}"
[ -f ostserver-complete_latest_2404_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-complete_latest_2404_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2404_amd64.deb)\"}"
[ -f ostserver-complete_latest_2204_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-complete_latest_2204_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_2204_amd64.deb)\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dbgsym_latest_2604_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2604_amd64.deb)\"}"
[ -f ostserver-dbgsym_latest_2404_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dbgsym_latest_2404_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2404_amd64.deb)\"}"
[ -f ostserver-dbgsym_latest_2204_amd64.deb ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dbgsym_latest_2204_amd64.deb)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dbgsym_latest_2204_amd64.deb)\"}"
[ -f ostserver_latest_fc_x86_64.rpm ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver_latest_fc_x86_64.rpm)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_fc_x86_64.rpm)\"}"
[ -f ostserver-devel_latest_fc_x86_64.rpm ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-devel_latest_fc_x86_64.rpm)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-devel_latest_fc_x86_64.rpm)\"}"
[ -f ostserver-complete_latest_fc_x86_64.rpm ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-complete_latest_fc_x86_64.rpm)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_fc_x86_64.rpm)\"}"
[ -f ostserver_latest_arch_x86_64.pkg.tar.zst ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver_latest_arch_x86_64.pkg.tar.zst)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver_latest_arch_x86_64.pkg.tar.zst)\"}"
[ -f ostserver-dev_latest_arch_x86_64.pkg.tar.zst ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-dev_latest_arch_x86_64.pkg.tar.zst)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-dev_latest_arch_x86_64.pkg.tar.zst)\"}"
[ -f ostserver-complete_latest_arch_x86_64.pkg.tar.zst ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ostserver-complete_latest_arch_x86_64.pkg.tar.zst)\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ostserver-complete_latest_arch_x86_64.pkg.tar.zst)\"}"
[ -f documentation/${DOC_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ${DOC_FILE_LATEST})\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${DOC_FILE_LATEST})\"}"
[ -f ${APK_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ${APK_FILE_LATEST})\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${APK_FILE_LATEST})\"}"
[ -f front/${WWW_ZIP_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"$(rename_nightly ${WWW_ZIP_LATEST})\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/$(rename_nightly ${WWW_ZIP_LATEST})\"}"
release-cli create --name "nightly" --tag-name nightly $ASSETS

echo "sync debian/changelog version"
sh ./CI/CI-sync-debian-changelog.sh
