# Atlas 0.5.1 release tests

The release includes 150 individual VST3s, the same 150 classes in one VST3 bundle, and 150 CLAP plug-ins on each platform. We built locally on x86-64 Linux and an Apple silicon Mac. [Archive checksums](SHA256SUMS) cover all 602 downloads.

0.5.1 rebuilds every plug-in against [GEDK e705a6e](https://github.com/offlineartisan/gedk/tree/e705a6e67b7d870d54cbaefdec0e7237d589b994), the current `main`, with the same Atlas patch. The 150 VST3 class IDs and display names are identical to 0.5.0, and the host probe’s stereo peaks for all 150 CLAP builds match 0.5.0 exactly. All tests below were repeated on the new binaries.

## VST3

The 150 unique Linux VST3 class IDs and display names match across the previously installed Atlas suite, the new suite and the 150 individual plug-ins. [Class inventory](build-kit/classes.tsv)

- On Linux, Steinberg’s SDK 3.8.1 validator passed 7,050 tests for the individual devices and 7,050 for the suite, with zero failures. [Results by bundle](build-kit/validator-summary.tsv)
- A second Linux run in extensive mode passed 80,550 tests for each installation option, 161,100 in total. These counts include the standard tests. [Extended results](build-kit/extensive-linux.tsv)
- On macOS, all 150 single-device bundles and the suite passed the SDK validator. An offscreen Cocoa host checked the editors for all 150 individual devices and all 150 suite classes.
- The validator intentionally tries rates outside Atlas’s supported 8–384 kHz range. Both builds reject those requests. The corresponding log messages do not count as test failures.
- In REAPER 7.86 on Linux, both installation options passed all 150 device checks. The test scanned the plug-ins, started playback, verified nonzero finite stereo peaks, saved and restored a changed parameter across reloading the effect, and checked that each editor painted a nonblank 752 × 346 frame. [Measurements and frame hashes](build-kit/reaper-summary.tsv)

The REAPER run used MIDI, stereo test signals or both, with a dummy audio device under Xvfb. It checks host integration and signal flow. It does not measure hardware latency or establish compatibility with every DAW.

## CLAP and platform checks

All 300 CLAP builds passed the host probe for device enumeration, parameters, state and audio or MIDI processing. The native editor checks covered all 150 X11 and all 150 Cocoa views. The [catalog screenshots](README.md#browse-by-use-case) show the shared editor designs introduced in 0.4.0.

All 301 Linux binaries loaded with the Debian 11 runtime (glibc 2.31). Editors need X11 or XWayland. All 301 Apple silicon bundles passed ad hoc signature verification. They are unnotarized and Gatekeeper may block them after download.

[Repeat the checks](build-kit/#reproduce-qa) · [Installation](README.md#installation)
