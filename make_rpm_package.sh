#!/bin/sh
set -eu

# Initialize
echo Initializing
REPO_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUILD_DIR=$(CDPATH= cd -- "$1" && pwd)
DISTRO_LABEL=${2:-native}
ORIG_DIR=$PWD
OUTPUT_DIR=${OUTPUT_DIR:-$ORIG_DIR}

command -v rpmbuild >/dev/null 2>&1 || {
    echo "rpmbuild not found" >&2
    exit 1
}

VERSION_NO=${VERSION_NO:-$(sed -n 's/^#define VERSION_SDR4P_STR "\([^"]*\)".*/\1/p' "$REPO_DIR/core/src/version.h")}
[ -n "$VERSION_NO" ] || {
    echo "Version no. not found" >&2
    exit 1
}

BUILD_NO=${BUILD_NO:-1}
RELEASE_NO=${BUILD_NO#-}
RELEASE_NO=${RELEASE_NO:-1}

WORK_DIR="$ORIG_DIR/.rpmbuild-$DISTRO_LABEL-$$"
SPEC_FILE="$WORK_DIR/SPECS/sdr4p.spec"

cleanup() {
    rm -rf "$WORK_DIR"
}
trap cleanup EXIT INT TERM

# Create directory structure
echo Create directory structure
mkdir -p "$WORK_DIR"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
mkdir -p "$OUTPUT_DIR"

# Create SPEC file
echo Create SPEC file
cat > "$SPEC_FILE" <<EOF
%global __requires_exclude ^(libsdrplay_api|libLimeSuite|libperseus-sdr|librfnm|libfobos|libhydrasdr|libdlcr|libbladeRF)[.]so

Name:           sdr4p
Version:        $VERSION_NO
Release:        $RELEASE_NO%{?dist}
Summary:        SDR receiver software
License:        GPLv3
Vendor:         Bas W.
URL:            https://github.com/Bas-W/SDR4P

%description
SDR++++ is a fork of SDR++ with additional features and improved functionality.

%install
DESTDIR=%{buildroot} cmake --install "$BUILD_DIR"

%files
%{_bindir}/sdr4p
%{_prefix}/lib/libsdrpp_core.so*
%{_prefix}/lib/sdrpp/plugins/
%{_datadir}/sdr4p/
%{_datadir}/applications/sdr4p.desktop
EOF

# Build package
echo Build package
rpmbuild --define "_topdir $WORK_DIR" -bb "$SPEC_FILE"

# Copy output
echo Copy output
find "$WORK_DIR/RPMS" -type f -name 'sdr4p-*.rpm' \
    -exec cp -v {} "$OUTPUT_DIR"/ \;