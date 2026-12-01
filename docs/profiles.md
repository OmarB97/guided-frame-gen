# Profiles

Written by `tools/make_profiles.py` from `console/profiles/profile_data.py` and
`console/profiles/profile_status.json`. Do not edit by hand.

A profile is one way to run this: a console output mode, a game frame rate and a data layout. Each has
one cheat file. Pick the row whose first column your capture card can deliver exactly as the console
sends it: no scaling, no colour conversion, no dropped frames.

| Your capture card must carry, untouched | Console output | Game | Screen shows | Profile | On a console |
|---|---|---|---|---|---|
| 1920x1080 at 59.94 Hz, 10-bit (P010) | 1920x1080, 60 Hz, HDR | 30 fps | 60 pictures a second (2X) | `1080p60` | This build ran on a PS5 Pro |
| 1920x1080 at 119.88 Hz, 10-bit (P010) | 1920x1080, 120 Hz, HDR | 40 fps | 120 pictures a second (3X) | `1080p120-40fps` | This build ran on a PS5 Pro |
| 2560x1440 at 59.94 Hz, 10-bit (P010) | 2560x1440, 60 Hz, HDR | 30 fps | 60 pictures a second (2X) | `standard-v2` | Earlier build ran on a PS5 Pro |
| 2560x1440 at 59.94 Hz, 10-bit (P010) | 2560x1440, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `standard-v2-sdr` | One trial, earlier build |
| 1920x1080 at 59.94 Hz, 10-bit (P010) | 1920x1080, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `1080p60-sdr` | Not run |
| 3840x2160 at 59.94 Hz, 10-bit (P010) | 3840x2160, 60 Hz, HDR | 30 fps | 60 pictures a second (2X) | `2160p60` | Not run |
| 3840x2160 at 59.94 Hz, 10-bit (P010) | 3840x2160, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `2160p60-sdr` | Not run |
| 2560x1440 at 59.94 Hz, 8-bit | 2560x1440, 60 Hz, HDR | 30 fps | 60 pictures a second (2X) | `standard-six-bit` | Not run |
| 3840x2160 at 59.94 Hz, 8-bit | 3840x2160, 60 Hz, HDR | 30 fps | 60 pictures a second (2X) | `2160p60-six-bit` | Not run |
| 2560x1440 at 59.94 Hz, 8-bit | 2560x1440, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `standard-sdr-six-bit` | Not run |
| 1920x1080 at 59.94 Hz, 8-bit | 1920x1080, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `1080p60-sdr-six-bit` | Not run |
| 3840x2160 at 59.94 Hz, 8-bit | 3840x2160, 60 Hz, SDR | 30 fps | 60 pictures a second (2X) | `2160p60-sdr-six-bit` | Not run |

All profiles are for a PS5 Pro and GTA VI 01.002.001 (each is also built with the label 01.002.002, see
[known-limits.md](known-limits.md)), and read the game's motion and depth buffers at
2560x1440. "Earlier build" means: that profile ran with an earlier build, and the file this tree builds
for it has not run on a console yet. Nothing here has run on a base PS5.

## What your capture card must carry

The data is in the exact values of the pixels. The card must hand the PC the console's picture uncompressed
and unscaled, in 10 bits (P010) for every profile whose first column says 10-bit. A compressed capture mode
(MJPG and the like) cannot carry the data.

| Profile | The card must capture, uncompressed | What that takes |
|---|---|---|
| `1080p120-40fps` | 1920x1080 at 120 Hz, 10-bit | An external USB card can do it on a 10 Gbit USB port. Tested: Elgato 4K X. |
| `standard-v2` | 2560x1440 at 60 Hz, 10-bit | The same, also on a 10 Gbit USB port. Tested: Elgato 4K X. |
| `1080p60` | 1920x1080 at 60 Hz, 10-bit | The same. According to the maker's published table the Elgato 4K X also does this on a 5 Gbit port; we have not tried that. |

According to its maker's published table (read on 1 Dec 2026), the Elgato 4K X captures 10-bit uncompressed up
to 3840x2160 at 30 Hz, 2560x1440 at 60 Hz and 1920x1080 at 120 Hz on a 10 Gbit USB port, and less on a 5 Gbit
port (2560x1440 at 30 Hz, 1920x1080 at 60 Hz). So these three are the 10-bit profiles that one external card can carry.

- **Your screen can be larger than the capture.** The PC scales the picture to the screen, so a 1440p or 4K
  screen at 120 Hz is served by the 1080p 120 Hz profile.
- **Not offered: 1440p at 120 Hz in 10 bits.** It needs a card that captures more in 10 bits than an external
  USB card does (an internal card), and we had none to test.
- **4K at 60 Hz in 10 bits** (`2160p60`) is built but simulated only, for the same reason.

## Each profile

| Profile | Cheat file | Data on the cable | Console side | Status |
|---|---|---|---|---|
| `1080p60` | `PPSA38500_01.002.001_motiondata_1080p60.json` | one data picture, format v2, 960x540 samples | helper + this one file | This console build ran in play on a PS5 Pro on 1 Dec 2026 for 4 minutes 50 seconds, with 120 Hz Output off and no fps unlocker: no error status, 30 data pictures a second. On the PC (1920x1080 at 59.94 Hz in P010, 2X) 8,699 of 8,702 game pictures were guided by the data, none was lost after the first second, none was stale and no data picture reached the screen. The person playing saw nothing wrong in play; closing the game was slow and ended with an error message, both times that day. The PC program was the build one comments-only commit before this tree's patch. After that run the close-game fix was added to the file. The file with the fix had one short check on 1 Dec 2026: a launch, about a minute of play with data on, and a close within a few seconds without a message. That check is its only run. |
| `1080p120-40fps` | `PPSA38500_01.002.001_motiondata_1080p120-40fps.json` | two data pictures per game frame: base (960x540 samples) and detail | the public fps unlocker + helper + this one file | This console build ran in play on a PS5 Pro on 1 Dec 2026, with the public fps unlocker v1.21: a sitting of 15 minutes and a session of 4 hours 16 minutes. No error status, and the slow-frame watch never tripped. The PC program in those sessions was built earlier that day. The PC program built from this tree's patch then played this profile for 112 minutes: 248,969 game pictures, 99.3 % with full detail, none late, no data picture on screen; 0.57 % were refused as a torn base, in bursts of up to nine seconds whose cause is not known, and the PC used its own estimate for them. |
| `standard-v2` | `PPSA38500_01.002.001_motiondata_standard-v2.json` | one data picture, format v2, 1280x720 samples | helper + this one file | An earlier build has been in use on a PS5 Pro since 28 Nov 2026. This tree's file sends the data picture before the game picture and carries the close-game fix; this file has not run on a console. Its 60 Hz code ran on 1 Dec 2026 with the `1080p60` file. |
| `standard-v2-sdr` | `PPSA38500_01.002.001_motiondata_standard-v2-sdr.json` | one data picture, format v2, 1280x720 samples | helper + this one file | One 4-minute trial on a PS5 Pro on 28 Nov 2026 with an earlier build. Not run with this build. |
| `1080p60-sdr` | `PPSA38500_01.002.001_motiondata_1080p60-sdr.json` | one data picture, format v2, 960x540 samples | helper + this one file | Simulated only; this file has not run on a console (the HDR file `1080p60` has). |
| `2160p60` | `PPSA38500_01.002.001_motiondata_2160p60.json` | one data picture, format v2, 1920x1080 samples | helper + this one file | Simulated only. Capturing 4K at 60 Hz in 10 bits needs an internal capture card; we had none to test. |
| `2160p60-sdr` | `PPSA38500_01.002.001_motiondata_2160p60-sdr.json` | one data picture, format v2, 1920x1080 samples | helper + this one file | Simulated only. Capturing 4K at 60 Hz in 10 bits needs an internal capture card; we had none to test. |
| `standard-six-bit` | `PPSA38500_01.002.001_motiondata_standard-six-bit.json` | one data picture, format v2, 853x720 samples, 6 bits per pixel | helper + this one file | Simulated only. The PC side has no reader for the 6-bit layout yet. |
| `2160p60-six-bit` | `PPSA38500_01.002.001_motiondata_2160p60-six-bit.json` | one data picture, format v2, 1280x1080 samples, 6 bits per pixel | helper + this one file | Simulated only. The PC side has no reader for the 6-bit layout yet. |
| `standard-sdr-six-bit` | `PPSA38500_01.002.001_motiondata_standard-sdr-six-bit.json` | one data picture, format v2, 853x720 samples, 6 bits per pixel | helper + this one file | Simulated only. The PC side has no reader for the 6-bit layout yet. |
| `1080p60-sdr-six-bit` | `PPSA38500_01.002.001_motiondata_1080p60-sdr-six-bit.json` | one data picture, format v2, 640x540 samples, 6 bits per pixel | helper + this one file | Simulated only. The PC side has no reader for the 6-bit layout yet. |
| `2160p60-sdr-six-bit` | `PPSA38500_01.002.001_motiondata_2160p60-sdr-six-bit.json` | one data picture, format v2, 1280x1080 samples, 6 bits per pixel | helper + this one file | Simulated only. The PC side has no reader for the 6-bit layout yet. |

The 60 Hz profiles can also drive a 120 Hz screen at 4X (three generated pictures per game picture).
That ran live on 28 Nov 2026 with `standard-v2`; in foliage it showed more faults than 2X.

Format v1 (profile `standard`, no header) was replaced by format v2 (`standard-v2`) on 28 Nov 2026 and is
no longer built. Also not built in this release: 30 fps at 120 Hz output (three data pictures per game frame), 40 fps with
SDR output, 720p, and anything for a base PS5. More about each profile:
[`console/profiles/README.md`](../console/profiles/README.md).
