#!/usr/bin/env bash
# Exercise the finished libraries in a glibc 2.31 process. Pass paths to
# extracted Linux .clap and .so binaries (the latter inside .vst3 bundles).
set -euo pipefail
: "${ATLAS_LINUX_LIB:?Set ATLAS_LINUX_LIB to the linker directory emitted by prepare-linux.sh}"
[[ "$#" -gt 0 ]] || { echo 'Usage: check-linux.sh BINARY ...' >&2; exit 2; }
kit=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$ATLAS_LINUX_LIB/../sys" && pwd)
arch=x86_64-linux-gnu
libs="$root/lib/$arch"
loader="$libs/ld-linux-x86-64.so.2"
work=$(mktemp -d "$root/../probe.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
compile() {
    gcc -std=c11 -O2 --sysroot="$root" -B"$root/usr/lib/$arch/" \
        -isystem "$root/usr/include/$arch" -L"$ATLAS_LINUX_LIB" "$@" -ldl -lm
}
compile "$kit/probe.c" -o "$work/clap"
compile -x c - -o "$work/vst" <<'C'
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <gnu/libc-version.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s failed: %s\n", argv[1], #x); return 1; } } while (0)
typedef struct { unsigned char cid[16]; int32_t cardinality; char category[32], name[64]; } Info;
typedef struct Factory Factory;
typedef struct {
    void (*query)(void), (*addref)(void);
    uint32_t (*release)(Factory *);
    void (*factory_info)(void);
    int32_t (*count)(Factory *);
    int32_t (*info)(Factory *, int32_t, Info *);
} Methods;
struct Factory { const Methods *v; };
int main(int argc, char **argv) {
    CHECK(argc==3 && !strcmp(gnu_get_libc_version(), "2.31"));
    int id=atoi(argv[2]), n=id ? 1 : 150;
    void *lib=dlopen(argv[1], RTLD_NOW|RTLD_LOCAL);
    if (!lib) { fprintf(stderr,"%s\n",dlerror()); return 1; }
    bool (*entry)(void *)=dlsym(lib,"ModuleEntry");
    bool (*leave)(void)=dlsym(lib,"ModuleExit");
    Factory *(*get)(void)=dlsym(lib,"GetPluginFactory");
    CHECK(entry && leave && get && entry(lib));
    Factory *factory=get();
    CHECK(factory && factory->v && factory->v->count(factory)==n);
    for (int i=0; i<n; ++i) {
        Info info={0};
        CHECK(factory->v->info(factory,i,&info)==0);
        CHECK(!memcmp(info.cid,"ATLSSTEREO01\0\1\0",15) && info.cid[15]==(id?id:i+1));
        CHECK(info.name[0] && !strcmp(info.category,"Audio Module Class"));
    }
    factory->v->release(factory);
    CHECK(leave() && !dlclose(lib));
    printf("PASS glibc 2.31 %s classes=%d\n",argv[1],n);
    return 0;
}
C
for path in "$@"; do
    file=$(realpath -- "$path")
    name=${file##*/}
    id=0
    if [[ $name =~ ^atlas-([0-9]{3})- ]]; then id=$((10#${BASH_REMATCH[1]})); fi
    case $name in
        *.clap) "$loader" --inhibit-cache --library-path "$libs" "$work/clap" "$file" "$id" "${ATLAS_VERSION:-0.5.1}" ;;
        *.so)   "$loader" --inhibit-cache --library-path "$libs" "$work/vst" "$file" "$id" ;;
        *) echo "Expected a .clap or .so binary, got $file" >&2; exit 2 ;;
    esac
done
