#!/bin/bash
#
# CI - Upload + Release - Latest (tracks the last tagged release)
#
# Runs right after release-job-tag, on the same tag pipeline. Does not
# depend on any build job's own (7-day-expiring) artifacts - instead it
# copies, asset by asset, straight from the tag's own package registry
# folder (already populated by CI-upload-release-tag.sh) over to the
# "latest" one, renaming ${CI_COMMIT_TAG} to "latest" in each filename
# along the way. A missing asset (curl failure) is silently skipped,
# same as every other optional asset in the sibling upload scripts - not
# every tag necessarily ships every package (e.g. 22.04/24.04/fedora are
# suspended today).
set -e
apk add curl
echo "delete previous"
curl --request DELETE --header "JOB-TOKEN: ${CI_JOB_TOKEN}" "${CI_API_V4_URL}/projects/${CI_PROJECT_ID}/releases/latest" || true

ASSETS=""

# copy_tag_asset <filename as uploaded by CI-upload-release-tag.sh>
# Downloads it from PACKAGE_REGISTRY_TAG, re-uploads the same bytes to
# PACKAGE_REGISTRY_LATEST under the same name with ${CI_COMMIT_TAG}
# replaced by "latest", and appends it to ASSETS - all three steps
# skipped silently if the download 404s (release-cli's own JOB-TOKEN
# auth covers both registry folders, no extra credentials needed).
copy_tag_asset()
{
    local tag_file="$1"
    local latest_file="${tag_file/${CI_COMMIT_TAG}/latest}"
    curl -fsSL --header "JOB-TOKEN: ${CI_JOB_TOKEN}" -o "${latest_file}" "${PACKAGE_REGISTRY_TAG}/${tag_file}" || return 0
    curl --location --header "JOB-TOKEN: ${CI_JOB_TOKEN}" --upload-file "${latest_file}" "${PACKAGE_REGISTRY_LATEST}/${latest_file}"
    ASSETS="$ASSETS --assets-link {\"name\":\"${latest_file}\",\"url\":\"${PACKAGE_REGISTRY_LATEST}/${latest_file}\"}"
}

echo "copy tag assets to latest"
copy_tag_asset "ostserver_${CI_COMMIT_TAG}_2404_amd64.deb"
copy_tag_asset "ostserver_${CI_COMMIT_TAG}_2204_amd64.deb"
copy_tag_asset "ostserver_${CI_COMMIT_TAG}_2604_amd64.deb"
copy_tag_asset "ostserver-dev_${CI_COMMIT_TAG}_2404_amd64.deb"
copy_tag_asset "ostserver-dev_${CI_COMMIT_TAG}_2204_amd64.deb"
copy_tag_asset "ostserver-dev_${CI_COMMIT_TAG}_2604_amd64.deb"
copy_tag_asset "ostserver-complete_${CI_COMMIT_TAG}_2404_amd64.deb"
copy_tag_asset "ostserver-complete_${CI_COMMIT_TAG}_2204_amd64.deb"
copy_tag_asset "ostserver-complete_${CI_COMMIT_TAG}_2604_amd64.deb"
copy_tag_asset "ostserver-dbgsym_${CI_COMMIT_TAG}_2404_amd64.deb"
copy_tag_asset "ostserver-dbgsym_${CI_COMMIT_TAG}_2204_amd64.deb"
copy_tag_asset "ostserver-dbgsym_${CI_COMMIT_TAG}_2604_amd64.deb"
copy_tag_asset "ostserver_${CI_COMMIT_TAG}_fc_x86_64.rpm"
copy_tag_asset "ostserver-devel_${CI_COMMIT_TAG}_fc_x86_64.rpm"
copy_tag_asset "ostserver-complete_${CI_COMMIT_TAG}_fc_x86_64.rpm"
copy_tag_asset "ostserver_${CI_COMMIT_TAG}_arch_x86_64.pkg.tar.zst"
copy_tag_asset "ostserver-dev_${CI_COMMIT_TAG}_arch_x86_64.pkg.tar.zst"
copy_tag_asset "ostserver-complete_${CI_COMMIT_TAG}_arch_x86_64.pkg.tar.zst"
copy_tag_asset "documentation_${CI_COMMIT_TAG}.tar.gz"
copy_tag_asset "ostcore_${CI_COMMIT_TAG}_www.zip"
copy_tag_asset "ostcore_${CI_COMMIT_TAG}.apk"

echo "create release"
release-cli create --name "latest" --tag-name latest $ASSETS
