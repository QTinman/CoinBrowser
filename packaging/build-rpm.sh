#!/bin/sh
# Builds CoinBrowser and wraps it in an RPM for Fedora.
#
#     packaging/build-rpm.sh
#     packaging/build-rpm.sh 0.1.1
#
# Needs: sudo dnf install qt6-qtbase-devel cmake gcc-c++ openssl-devel rpm-build
# Output: packaging/dist. Install it with: sudo dnf install packaging/dist/coinbrowser-*.rpm
set -eu

version="${1:-0.1.1}"
case "$version" in
    *[!0-9.]*|"") echo "Version '$version' must be numeric, like 0.1.1." >&2; exit 1 ;;
esac

root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/build-release"
dist="$root/packaging/dist"

command -v rpmbuild >/dev/null || { echo "rpmbuild was not found. Install it with: sudo dnf install rpm-build" >&2; exit 1; }

echo "CoinBrowser $version"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DCOINBROWSER_VERSION="$version" >/dev/null
cmake --build "$build"

mkdir -p "$dist"
(cd "$build" && cpack -G RPM -B "$dist" >/dev/null)
rm -rf "$dist/_CPack_Packages"

rpm=$(ls -t "$dist"/coinbrowser-"$version"-*.rpm | head -n 1)
echo
echo "$rpm  ($(du -h "$rpm" | cut -f1))"
echo "SHA-256: $(sha256sum "$rpm" | cut -d' ' -f1)"
echo "Install: sudo dnf install $rpm"
