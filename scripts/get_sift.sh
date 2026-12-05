#!/usr/bin/env bash
# Downloads SIFT1M (128-d, 1M base vectors, 10k queries) into data/sift/.
# Idempotent: does nothing if data/sift/sift_base.fvecs already exists.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${SIFT_DIR:-$ROOT/data/sift}"
URL="ftp://ftp.irisa.fr/local/texmex/corpus/sift.tar.gz"

if [ -f "$DEST/sift_base.fvecs" ]; then
    echo "SIFT already present in $DEST"
    exit 0
fi

mkdir -p "$DEST"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "Downloading $URL (~161 MB) ..."
curl -fL --retry 3 -o "$TMP/sift.tar.gz" "$URL"
tar -xzf "$TMP/sift.tar.gz" -C "$TMP"
# The archive unpacks to sift/{sift_base,sift_query,sift_learn}.fvecs, sift_groundtruth.ivecs
mv "$TMP"/sift/* "$DEST"/
echo "SIFT ready in $DEST"
