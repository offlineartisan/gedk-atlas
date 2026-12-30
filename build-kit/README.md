# Build Atlas 0.5 in CLAP and VST3

Use Python 3.9+, Bash, Git 2.37 or later, and Rust 1.95 or later with Cargo. Linux builds need a C toolchain, pkg-config and ALSA development headers. On macOS install Xcode Command Line Tools.

From a directory containing a checkout of this catalog and a plugin, run

```bash
bash gedk-atlas/build-kit/build.sh ./atlas-001-universalthroat
```

The helper builds the native architecture and writes both formats with the license notices into the plugin’s `dist/` directory. Pass a second argument to choose a different output directory. Install the files as described in the [catalog](../README.md#installation). For a 0.4 checkout use the [0.4 kit](https://github.com/offlineartisan/gedk-atlas/tree/e2b44e6/build-kit).

## Shared dependencies

The helper uses [GEDK at abe146e](https://github.com/offlineartisan/gedk/tree/abe146e770c4f711a08945a2873faec18fcd5956) plus [the Atlas patch](gedk-atlas.patch). The patch adds the audio controls, Atlas DSP modules, panel fonts and typography used by the editors. Cargo uses [pinned dependencies](Cargo.lock.in) with the plugin’s own package name and version. Builds use temporary sources under `~/scratch` and leave both checkouts unchanged.

For repeated builds, prepare a new directory once and reuse it with a shared Cargo cache.

```bash
export ATLAS_GEDK="$HOME/scratch/atlas-gedk"
export CARGO_TARGET_DIR="$HOME/scratch/atlas-target"
bash gedk-atlas/build-kit/prepare-gedk.sh "$ATLAS_GEDK"
bash gedk-atlas/build-kit/build.sh ./atlas-001-universalthroat
bash gedk-atlas/build-kit/build.sh ./atlas-150-ethertap
```

Set `GEDK_GIT` to an existing local GEDK checkout containing the pinned commit to skip the GitHub download. With the required Cargo dependencies already cached, also set `CARGO_NET_OFFLINE=true` for an offline build.

Keep the plugin’s license and notices alongside [the font licenses](FONT-LICENSES.txt) when redistributing builds. The patched source includes the shared DSP notices in `crates/gedk-fx-audio/src/atlas/NOTICES.md`.

## Build all devices

Every 0.5 repository includes the complete engine and the same ordered device table. The batch tool compiles one shared Rust library per format and links a separate entry point for each device. The VST3 suite exports all 150 classes. Its class IDs match the individual plug-ins, so install only one form of each device.

On x86-64 Linux, the release build uses Debian 11 link libraries. The host provides the runtime libraries.

```bash
bash gedk-atlas/build-kit/prepare-linux.sh "$HOME/scratch/atlas-linux"
export ATLAS_LINUX_LIB="$HOME/scratch/atlas-linux/lib"
```

On either target, run the two builds sequentially. To run Steinberg’s tests during packaging, set `ATLAS_VALIDATOR` to the absolute path to the VST 3 SDK validator. The [SDK](https://github.com/steinbergmedia/vst3sdk/tree/v3.8.1_build_84) contains the validator source.

```bash
out="$HOME/scratch/atlas-0.5"
python3 gedk-atlas/build-kit/batch.py atlas-001-universalthroat "$out" vst3
python3 gedk-atlas/build-kit/batch.py atlas-001-universalthroat "$out" clap
```

Each format has a separate output directory. Standard output lists the archive checksums. Set `ATLAS_ONLY` to an ID from 1 through 150, or 0 for the VST3 suite. Set `ATLAS_JOBS` for parallel links. The builder signs Mac bundles ad hoc and verifies each signature. These builds are not notarized.

## Reproduce QA

- [probe.c](probe.c) checks CLAP ports, automation, saved state, audio and MIDI. Its header includes native X11 and Cocoa gesture test commands.
- [vst-cocoa.mm](vst-cocoa.mm) checks the VST3 editor in an offscreen Cocoa window. Compile with the command at the top of the file.
- [check-linux.sh](check-linux.sh) loads the finished plug-ins with the Debian 11 runtime downloaded by [prepare-linux.sh](prepare-linux.sh). Pass the paths of the Linux CLAP files and VST3 shared objects. Use `ATLAS_LINUX_LIB` from above.
- [Steinberg validator](https://steinbergmedia.github.io/vst3_dev_portal/pages/What%2Bis%2Bthe%2BVST%2B3%2BSDK/Validator.html) checks each VST3 class. Atlas accepts rates from 8 to 384 kHz. The validator prints messages for its two out-of-range probes. Check its final test count and exit status.
