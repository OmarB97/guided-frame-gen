# Will my capture card work?

It needs to give Windows 1920x1080 at 120 Hz in P010 (that's 10-bit HDR) and leave the image alone, so no scaling and no tone mapping. The motion data rides in those 10 bits, and Veyra only reads it from a P010 capture.

I've only run this on an Elgato 4K X. Everything else below comes from the makers' spec sheets, so it's my best guess until someone tries it.

| Card | v2.0 (120 Hz) | Notes |
|---|---|---|
| Elgato 4K X | Works, it's what I use | Needs a 10 Gbit USB port (USB 3.2 Gen 2). On a 5 Gbit port it only does 60 Hz in 10-bit. Set Input range to Limited. |
| Elgato 4K Pro (the PCIe one) | Should work | Elgato lists 1080p 120 HDR in P010 for it. Not tried. |
| AVerMedia Live Gamer 4K 2.1 (GC575) and Live Gamer Ultra 2.1 (GC553G2) | Don't know | Both list P010, but I couldn't find whether HDR goes up to 1080p 120. One review says HDR capture stops at 1440p 60. |
| Magewell Pro Capture | Don't know | Veyra has its own option for these cards. I couldn't check the 10-bit 120 Hz mode. |
| Elgato 4K S | Not with v2.0 | HDR capture stops at 1080p 60. It should fit the 60 Hz setup in v2.1 (not run on hardware yet). |
| Any card on a 5 Gbit USB port (HD60 X and similar) | Not with v2.0 | 1080p 120 in 10-bit is about 6 Gbit/s uncompressed, which is more than the port carries. Also v2.1. |

## Check yours in a minute

You don't need the console for this.

1. Plug the card in and open Veyra.
2. Pick Capture card on the home screen and choose your card.
3. Open the resolution, rate and pixel format lists.

If you can pick 1920x1080, 119.88 or 120, and P010 together, it's worth trying. If P010 only shows up at 60, or 120 only comes with NV12 or YUY2, it won't work with v2.0, and v1.0.2 or the 60 Hz setup in v2.1 (not run on hardware yet) is the one for you.

Veyra's own wiki has a [capture card compatibility page](https://github.com/Likely7/Veyra-NRVideo/wiki) with cards other people have run.

If you try a card that isn't in the table, open an issue and tell me what happened. I'll add it.
