#!/usr/bin/env bash
set -euo pipefail

workspace=$(cd -- "$(dirname -- "$0")/../.." && pwd)
checkout="$workspace/JUCE"
upstream=https://github.com/juce-framework/JUCE.git
releases=https://github.com/juce-framework/JUCE/releases
# Resolve the public redirect without using the rate-limited Releases API.
release_url=$(curl --fail --silent --show-error --location --head \
    --output /dev/null --write-out '%{url_effective}' "$releases/latest")
release=${release_url##*/}

if [[ $release_url != "$releases/tag/$release" || ! $release =~ ^[0-9]+\.[0-9]+\.[0-9]+(-security)?$ ]]; then
    printf 'Unexpected JUCE release URL: %s\n' "$release_url" >&2
    exit 1
fi

if [[ ! -e $checkout ]]; then
    git clone --depth 1 --branch "$release" -- "$upstream" "$checkout"
else
    if [[ $(git -C "$checkout" remote get-url origin) != "$upstream" ]]; then
        printf 'JUCE checkout has an unexpected origin: %s\n' "$checkout" >&2
        exit 1
    fi
    if [[ -n $(git -C "$checkout" status --porcelain) ]]; then
        printf 'Commit or move local JUCE changes before updating %s\n' "$checkout" >&2
        exit 1
    fi
    git -C "$checkout" fetch --depth 1 origin "refs/tags/$release:refs/tags/$release"
    git -C "$checkout" switch --detach "refs/tags/$release"
fi

printf 'JUCE %s at %s\n' "$release" "$checkout"
