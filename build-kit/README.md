# Build one Atlas CLAP plugin

Use Bash, Git 2.37 or later, and Rust 1.95 or later with Cargo. Linux builds need a C toolchain, pkg-config and ALSA development headers. On macOS install Xcode Command Line Tools.

From a directory containing a checkout of this catalog and a plugin, run

```bash
bash gedk-atlas/build-kit/build.sh ./atlas-001-universalthroat
```

The helper builds the native architecture and writes the plugin and font notices into the plugin’s `dist/` directory. Pass a second argument to choose a different output directory. Copy the resulting `.clap` file to `~/.clap/` on Linux or the entire ad hoc signed `.clap` bundle to `~/Library/Audio/Plug-Ins/CLAP/` on macOS. Rescan in your host.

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

## Release a set

The 0.4.0 editions share the same engine, artwork and selector table across all 150 source trees. To build all the individual libraries from one unmodified 0.4.0 checkout, use Python 3.9+ and a C compiler on a native Linux x86-64 or Apple Silicon machine.

```bash
python3 gedk-atlas/build-kit/batch.py atlas-001-universalthroat "$HOME/scratch/atlas-0.4"
```

The batch builder compiles the shared engine once, links each device into a separate library, signs Mac bundles locally and runs [the host probe](probe.c) against each binary before packaging it. Each output has a matching QA log in its own subdirectory. Standard output lists SHA-256 digests and archive names. Set `ATLAS_JOBS` to adjust parallel link jobs or `ATLAS_LIMIT` for a smaller first run.

To test native GUI events, compile `probe.c` with `-DATLAS_GUI` using the platform command at the top of the file. The test attaches the editor to a real parent view and checks the rendered child, hover, bypass, parameter drags, wheel steps, right-click reset and teardown. Use Xvfb on Linux and a logged-in desktop session on macOS.
