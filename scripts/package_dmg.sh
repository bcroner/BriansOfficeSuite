#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-1.2.0}"
BUILD_DIR="${2:-build}"
APP_BUNDLE="${BUILD_DIR}/BriansOfficeSuite.app"
CLI_BIN="${BUILD_DIR}/bos-cli"
DIST_DIR="dist"
STAGING_DIR="${DIST_DIR}/dmg_staging"
DMG_NAME="BriansOfficeSuite-${VERSION}-macOS.dmg"
DMG_PATH="${DIST_DIR}/${DMG_NAME}"

if [ ! -d "${APP_BUNDLE}" ]; then
    echo "Building Release bundle first..."
    cmake -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
    cmake --build "${BUILD_DIR}" -j"$(sysctl -n hw.ncpu)"
fi

rm -rf "${STAGING_DIR}" "${DMG_PATH}"
mkdir -p "${STAGING_DIR}"

cp -R "${APP_BUNDLE}" "${STAGING_DIR}/"
ln -s /Applications "${STAGING_DIR}/Applications"
if [ -f "${CLI_BIN}" ]; then
    cp "${CLI_BIN}" "${STAGING_DIR}/bos-cli"
fi

hdiutil create \
    -volname "BriansOfficeSuite ${VERSION}" \
    -srcfolder "${STAGING_DIR}" \
    -ov \
    -format UDZO \
    "${DMG_PATH}"

rm -rf "${STAGING_DIR}"
echo "Created macOS release disk image: ${DMG_PATH}"
