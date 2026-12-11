# TASK200: the iPhone Duo's second screen

The iPhone Duo simulator has two integrated displays, `primary` (the outer, 1398x2034) and `primary-1`
(the inner, 2007x2853), and `xcrun simctl io <udid> screenConfig --display=<d> power on|off` is the only
lever on them. This card traces how SDL3 and UIKit report the two screens to the game, reproduces the
toggle that once trapped SpringBoard, and adds a toggle scenario to `scripts/ios-sim.sh`. Plan anchor:
[TASK172](TASK172.md).

## Trace

(in progress)
