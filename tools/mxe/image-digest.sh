#!/usr/bin/env bash
# Prints the digest that an image's tag points to in the GitHub container
# registry, such as "sha256:7733…". windows-build.yml compares it with the one
# in tools/mxe/image, so a release can't be built in another image than the one
# recorded there without that file being changed.
#
# Usage: tools/mxe/image-digest.sh <owner/name> <tag>
# Reads a private image with GITHUB_TOKEN, if it's set.
set -euo pipefail

image="${1:?usage: $0 <owner/name> <tag>}"
tag="${2:?usage: $0 <owner/name> <tag>}"

auth=()
if [[ -n "${GITHUB_TOKEN:-}" ]]; then
  auth=(-u "token:$GITHUB_TOKEN")
fi
token=$(curl -fsS "${auth[@]}" "https://ghcr.io/token?service=ghcr.io&scope=repository:$image:pull" \
  | sed -n 's/.*"token":"\([^"]*\)".*/\1/p') || true
if [[ -z "$token" ]]; then
  echo "Couldn't get a token to read $image from ghcr.io" >&2
  exit 1
fi

# Every kind of manifest, so the registry gives the digest of what the tag
# points to, as docker pull would, rather than one it converted
digest=$(curl -fsS -I -H "Authorization: Bearer $token" \
  -H "Accept: application/vnd.oci.image.index.v1+json" \
  -H "Accept: application/vnd.docker.distribution.manifest.list.v2+json" \
  -H "Accept: application/vnd.oci.image.manifest.v1+json" \
  -H "Accept: application/vnd.docker.distribution.manifest.v2+json" \
  "https://ghcr.io/v2/$image/manifests/$tag" \
  | tr -d '\r' | sed -n 's/^docker-content-digest: *//Ip') || true
if [[ -z "$digest" ]]; then
  echo "ghcr.io has no $image:$tag" >&2
  exit 1
fi
printf '%s\n' "$digest"
