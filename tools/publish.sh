#!/usr/bin/env bash
# Run from the directory containing the five build artifacts.
set -euo pipefail
tag=${GITHUB_REF_NAME:?Missing release tag}
repo=${GITHUB_REPOSITORY:?Missing repository}
[[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || exit 2
version=${tag#v}
source=$(cd "$(dirname "$0")/.." && pwd)
notes="$source/docs/releases/$version.md"
test -s "$notes"
files=(OpenBHD-Editor-Setup-x64.exe OpenBHD-Editor-Windows-x64.zip
       OpenBHD-Editor-x86_64.AppImage org.openbhd.Editor.flatpak OpenBHD-Editor-Linux-x64.zip)
for asset in "${files[@]}"; do
  test -s "$asset" && test ! -L "$asset" || exit 1
  grep -Fq "/releases/download/$tag/$asset)" "$notes"
done
for platform in Linux Windows; do
  zip=OpenBHD-Editor-$platform-x64.zip
  unzip -tq "$zip"
  unzip -p "$zip" OpenBHD-Editor/CHANGELOG.md | cmp - "$source/CHANGELOG.md"
  unzip -p "$zip" OpenBHD-Editor/examples/water-tower.json | cmp - "$source/examples/water-tower.json"
done
sha256sum "${files[@]}" > SHA256SUMS
if [[ ${1:-} == --check ]]; then exit 0; fi
test "$GITHUB_REF" = "refs/tags/$tag"
files+=(SHA256SUMS)
gh release create "$tag" --repo "$repo" --verify-tag --draft \
  --title "OpenBHD Editor $version" --notes-file "$notes" "${files[@]}"
api="repos/$repo/releases"
id=$(gh api "$api" --jq ".[] | select(.draft and .tag_name == \"$tag\") | .id")
[[ $id =~ ^[0-9]+$ ]]
assets=$(gh api "$api/$id/assets")
jq -e 'length == 6 and all(.[]; .state == "uploaded")' <<<"$assets" >/dev/null
mkdir verify
for asset in "${files[@]}"; do
  key=$(jq -er --arg name "$asset" '.[] | select(.name == $name) | .id' <<<"$assets")
  gh api -H 'Accept: application/octet-stream' "$api/assets/$key" >"verify/$asset"
  cmp "$asset" "verify/$asset"
done
(cd verify && sha256sum -c SHA256SUMS)
gh api --method PATCH "$api/$id" -F draft=false --jq .html_url
