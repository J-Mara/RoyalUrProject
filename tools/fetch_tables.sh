#!/bin/bash
# Download the solved tables from the GitHub release instead of computing them
# (`./build/ur solve` takes ~14 min, `./build/ur certify` ~25 min more).
#
# usage: tools/fetch_tables.sh [all|values|policy]      (default: all)
#   values: win probability of every position (908 MB download, 1.1 GB unpacked)
#   policy: certified best move for every position and roll (24 MB, 263 MB unpacked)
#
# Files are checked against the release's SHA256SUMS and unpacked into data/.
# Check them afterwards with:  ./build/ur check 7   and   ./build/ur policycheck
# Formats: docs/DATA.md.
set -euo pipefail

TAG=${UR_TABLES_TAG:-v1.0.0}
REPO=J-Mara/RoyalUrProject
WHAT=${1:-all}
case "$WHAT" in
    all) FILES="ur-finkel-values.tar.xz ur-finkel-policy.tar.xz" ;;
    values) FILES="ur-finkel-values.tar.xz" ;;
    policy) FILES="ur-finkel-policy.tar.xz" ;;
    *) echo "usage: $0 [all|values|policy]" >&2; exit 2 ;;
esac

cd "$(dirname "$0")/.."
TMP=data/.download
mkdir -p "$TMP"

# Downloads one release asset. UR_TABLES_USE_GH=1 uses the GitHub CLI instead of curl
# (needed only for an unpublished draft release).
fetch() {
    if [ "${UR_TABLES_USE_GH:-0}" = 1 ]; then
        gh release download "$TAG" -R "$REPO" -p "$1" -D "$TMP" --clobber
    else
        curl -fL --retry 3 -o "$TMP/$1" "https://github.com/$REPO/releases/download/$TAG/$1"
    fi
}

if command -v sha256sum >/dev/null; then SHA="sha256sum"; else SHA="shasum -a 256"; fi

fetch SHA256SUMS
for f in $FILES; do
    echo "== $f"
    fetch "$f"
    (cd "$TMP" && grep "  $f\$" SHA256SUMS | $SHA -c -)
    tar -xJf "$TMP/$f" -C data
    rm "$TMP/$f"
done
rm -rf "$TMP"
echo "Unpacked into data/. Verify with: ./build/ur check 7 && ./build/ur policycheck"
