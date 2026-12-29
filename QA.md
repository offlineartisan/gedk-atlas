# Atlas 0.4.0 editor checks

All 150 editors were reviewed at their native 752 × 346 size. Each editor uses one of the 20 instrument designs in GEDK. The [catalog](README.md#design-systems) links to the editors in each set.

| Check | Coverage | Result |
|---|---|---|
| Full-size visual review | All 150 editors | Corrected meter overflow, note markers touching layer labels, and faint annotations |
| Render and interaction tests | All 150 editors | Passed macro and track drags, fine adjustments, scroll steps, bypass, reset, and a second render after editing |
| Native Linux input | 150 x86-64 CLAPs | Passed X11 embedding, painting, hover, bypass, drag, wheel, reset, root-key steps, hide and teardown |
| Native Mac input | 150 arm64 CLAP bundles | Passed the same gestures in Cocoa child views and verified ad hoc signatures |
| CLAP host checks | 300 binaries | Passed one-device enumeration, 13 automatable parameters, state round trip, audio and MIDI checks |
| Image consistency | 150 screenshots | An independent build reproduced each captured Linux editor frame byte for byte |

The [host probe](build-kit/probe.c) runs each binary in its own process. It feeds a test signal or MIDI event and checks for finite stereo output or the expected MIDI events. It exercises the native interfaces in an isolated X11 display and offscreen Cocoa windows. These checks do not cover every DAW, external model or preset.

The screenshots show the actual software-rendered plug-in panels. The QA test drives an instrument with a MIDI note or an effect with synthetic stereo input to populate meters. Different input or host settings will change the live displays.

See the [build instructions](build-kit/) to repeat the tests against a local binary. Compare downloads with the [archive checksums](SHA256SUMS).
