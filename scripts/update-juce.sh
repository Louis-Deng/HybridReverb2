#!/usr/bin/env bash
set -euo pipefail

workspace=$(cd -- "$(dirname -- "$0")/../.." && pwd)
checkout="$workspace/JUCE"
upstream=https://github.com/juce-framework/JUCE.git
release=$(curl --fail --silent --show-error --location \
    https://api.github.com/repos/juce-framework/JUCE/releases/latest |
    python3 -c 'import json, sys; print(json.load(sys.stdin)["tag_name"])')

if [[ ! $release =~ ^[0-9]+\.[0-9]+\.[0-9]+(-security)?$ ]]; then
    printf 'Unexpected JUCE release tag: %s\n' "$release" >&2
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
