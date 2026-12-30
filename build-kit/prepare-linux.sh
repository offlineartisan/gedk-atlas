#!/usr/bin/env bash
# Create a build-only Debian 11 linker directory. The plug-in loads the end
# user's glibc and libgcc at runtime. No RPATH, bundled libc or root access.
# Example: bash prepare-linux.sh "$HOME/scratch/atlas-linux"
# export ATLAS_LINUX_LIB="$HOME/scratch/atlas-linux/lib"
# At final cdylib link only, pass rustc: -L "native=$ATLAS_LINUX_LIB"
# For a single Cargo library: cargo rustc --release --lib -- -L "native=$ATLAS_LINUX_LIB"
set -euo pipefail
out=${1:?Usage: prepare-linux.sh NEW_DIRECTORY}
[[ $(uname -sm) == "Linux x86_64" ]] || { echo 'Use x86-64 Linux' >&2; exit 1; }
mkdir -p "$(dirname "$out")"
mkdir -- "$out"
cd -- "$out"
mkdir lib sys
fetch() {
    local path=$1 digest=$2 deb=${1##*/}
    curl --fail --silent --show-error --location --retry 3 \
        "https://deb.debian.org/debian/pool/main/g/$path" -o "$deb"
    printf '%s  %s\n' "$digest" "$deb" | sha256sum --check --quiet -
    ar p "$deb" data.tar.xz | tar -xJf - -C sys
}
fetch glibc/libc6_2.31-13+deb11u11_amd64.deb 05f7264da867b37f4c5ce49266b558ea1e81e05a9464f623152fca70f3550282
fetch glibc/libc6-dev_2.31-13+deb11u11_amd64.deb e7f7b45d9c5cfcf37609f0b6efd3c645272c812144703af89dfd32218fcb0fd3
fetch gcc-10/libgcc-s1_10.2.1-6_amd64.deb e478f2709d8474165bb664de42e16950c391f30eaa55bc9b3573281d83a29daf
arch=x86_64-linux-gnu
for so in libm.so.6 libpthread.so.0 libdl.so.2 librt.so.1 libgcc_s.so.1; do
    ln -s "../sys/lib/$arch/$so" "lib/${so%.*}"
done
# Retain the glibc nonshared stat functions and the loader's TLS resolver.
# Resolve these paths relative to this dedicated build root, never the host.
cat >lib/libc.so <<EOF
GROUP ( "$PWD/sys/lib/$arch/libc.so.6" "$PWD/sys/usr/lib/$arch/libc_nonshared.a" AS_NEEDED ( "$PWD/sys/lib/$arch/ld-linux-x86-64.so.2" ) )
EOF
printf 'export ATLAS_LINUX_LIB=%q\n' "$PWD/lib"
