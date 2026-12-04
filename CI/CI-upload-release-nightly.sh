#!/bin/bash
#
# CI - Upload + Release - Nightly
#
# Same delete-then-recreate pattern as CI-upload-release-latest.sh, a
# different rolling release/package ("nightly" instead of "latest") so a
# push to a feature branch never touches the real latest release. Only
# the subset of artifacts that actually build outside of main/MR/tag
# (release-job-nightly's own dependencies in .gitlab-ci.yml) is handled
# here - no 22.04/24.04/fedora/arch.
#
# The build jobs' own file names still say "latest" (shared variables with
# release-job-latest - DEB_FILE_LATEST/APK_FILE_LATEST/etc, changing them
# would also affect that other release). Renamed here instead, once, at
# upload time, so what actually shows up on the nightly release page says
# "nightly" rather than "latest" - a dev build from an arbitrary branch
# must never look like the real latest release.
set -e
apk add curl
echo "delete previous"
curl --request DELETE --header "JOB-TOKEN: ${CI_JOB_TOKEN}" "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/releases/nightly" || true

DEB_NIGHTLY="ostserver_nightly_2604_amd64.deb"
DEB_DEV_NIGHTLY="ostserver-dev_nightly_2604_amd64.deb"
DEB_COMPLETE_NIGHTLY="ostserver-complete_nightly_2604_amd64.deb"
DEB_DBGSYM_NIGHTLY="ostserver-dbgsym_nightly_2604_amd64.deb"
DOC_FILE_NIGHTLY="${DOC_FILE_LATEST/latest/nightly}"
APK_FILE_NIGHTLY="${APK_FILE_LATEST/latest/nightly}"
WWW_ZIP_NIGHTLY="${WWW_ZIP_LATEST/latest/nightly}"

echo "upload packages"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/${DEB_NIGHTLY}"
# ostserver-dev - headers consumers like ost/ostmodules build against -
# was only ever a build-job artifact before, never actually published.
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/${DEB_DEV_NIGHTLY}"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/${DEB_COMPLETE_NIGHTLY}"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dbgsym_latest_2604_amd64.deb "${PACKAGE_REGISTRY_NIGHTLY}/${DEB_DBGSYM_NIGHTLY}"
[ -f documentation/${DOC_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file documentation/${DOC_FILE_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/${DOC_FILE_NIGHTLY}"
[ -f ${APK_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ${APK_FILE_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/${APK_FILE_NIGHTLY}"
[ -f front/${WWW_ZIP_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file front/${WWW_ZIP_LATEST} "${PACKAGE_REGISTRY_NIGHTLY}/${WWW_ZIP_NIGHTLY}"
echo "create release"
ASSETS="--assets-link {\"name\":\"${DEB_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${DEB_NIGHTLY}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_DEV_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${DEB_DEV_NIGHTLY}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_COMPLETE_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${DEB_COMPLETE_NIGHTLY}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_DBGSYM_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${DEB_DBGSYM_NIGHTLY}\"}"
[ -f documentation/${DOC_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${DOC_FILE_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${DOC_FILE_NIGHTLY}\"}"
[ -f ${APK_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${APK_FILE_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${APK_FILE_NIGHTLY}\"}"
[ -f front/${WWW_ZIP_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${WWW_ZIP_NIGHTLY}\",\"url\":\"${PACKAGE_REGISTRY_NIGHTLY}/${WWW_ZIP_NIGHTLY}\"}"
release-cli create --name "nightly" --tag-name nightly --ref "$CI_COMMIT_SHA" $ASSETS
