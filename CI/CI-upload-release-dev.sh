#!/bin/bash
#
# CI - Upload + Release - Dev
#
# Same delete-then-recreate pattern as CI-upload-release-nightly.sh, a
# different rolling release/package ("dev" instead of "nightly") so a
# push to a feature branch never touches the real nightly release. Only
# the subset of artifacts that actually build outside of main/MR/tag
# (release-job-dev's own dependencies in .gitlab-ci.yml) is handled
# here - no 22.04/24.04/fedora/arch.
#
# The build jobs' own file names still say "latest" (shared variables with
# release-job-nightly - DEB_FILE_LATEST/APK_FILE_LATEST/etc, changing them
# would also affect that other release). Renamed here instead, once, at
# upload time, so what actually shows up on the dev release page says
# "dev" rather than "latest" - a dev build from an arbitrary branch
# must never look like the real nightly or latest release.
set -e
apk add curl
echo "delete previous"
curl --request DELETE --header "JOB-TOKEN: ${CI_JOB_TOKEN}" "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/releases/dev" || true

DEB_DEV="ostserver_dev_2604_amd64.deb"
DEB_DEV_DEV="ostserver-dev_dev_2604_amd64.deb"
DEB_COMPLETE_DEV="ostserver-complete_dev_2604_amd64.deb"
DEB_DBGSYM_DEV="ostserver-dbgsym_dev_2604_amd64.deb"
DOC_FILE_DEV="${DOC_FILE_LATEST/latest/dev}"
APK_FILE_DEV="${APK_FILE_LATEST/latest/dev}"
WWW_ZIP_DEV="${WWW_ZIP_LATEST/latest/dev}"

echo "upload packages"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver_latest_2604_amd64.deb "${PACKAGE_REGISTRY_DEV}/${DEB_DEV}"
# ostserver-dev - headers consumers like ost/ostmodules build against -
# was only ever a build-job artifact before, never actually published.
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dev_latest_2604_amd64.deb "${PACKAGE_REGISTRY_DEV}/${DEB_DEV_DEV}"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-complete_latest_2604_amd64.deb "${PACKAGE_REGISTRY_DEV}/${DEB_COMPLETE_DEV}"
curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ostserver-dbgsym_latest_2604_amd64.deb "${PACKAGE_REGISTRY_DEV}/${DEB_DBGSYM_DEV}"
[ -f documentation/${DOC_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file documentation/${DOC_FILE_LATEST} "${PACKAGE_REGISTRY_DEV}/${DOC_FILE_DEV}"
[ -f ${APK_FILE_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file ${APK_FILE_LATEST} "${PACKAGE_REGISTRY_DEV}/${APK_FILE_DEV}"
[ -f front/${WWW_ZIP_LATEST} ] && curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file front/${WWW_ZIP_LATEST} "${PACKAGE_REGISTRY_DEV}/${WWW_ZIP_DEV}"
echo "create release"
ASSETS="--assets-link {\"name\":\"${DEB_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${DEB_DEV}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_DEV_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${DEB_DEV_DEV}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_COMPLETE_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${DEB_COMPLETE_DEV}\"}"
ASSETS="$ASSETS --assets-link {\"name\":\"${DEB_DBGSYM_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${DEB_DBGSYM_DEV}\"}"
[ -f documentation/${DOC_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${DOC_FILE_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${DOC_FILE_DEV}\"}"
[ -f ${APK_FILE_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${APK_FILE_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${APK_FILE_DEV}\"}"
[ -f front/${WWW_ZIP_LATEST} ] && ASSETS="$ASSETS --assets-link {\"name\":\"${WWW_ZIP_DEV}\",\"url\":\"${PACKAGE_REGISTRY_DEV}/${WWW_ZIP_DEV}\"}"
release-cli create --name "dev" --tag-name dev --ref "$CI_COMMIT_SHA" $ASSETS
