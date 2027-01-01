# Experimental 120 Hz geometry rendering

Use a local build from this branch. Start the launcher with
`OR2_NATIVE120=1` in its environment, choose **120 Hz 3D** under
**Frame rate** and apply. Clear the variable at launch to use RC6's
optical mode again. Existing 60 and 120 Hz settings files still work.
The test assumes the NVIDIA compatibility OpenGL path with GL 4.5,
DXGI presentation and a display reporting at least 119 Hz.
Use TAA or SMAA. Active DLAA currently keeps the game at 60 Hz.

## What updates

Each arcade tick submits its regular scene. The SDX renderer captures
graphics commands, snapshots transient client data and reissues the scene
with a second colour attachment selected. Indexed meshes receive a
half-step clip transform from adjacent camera or mesh samples. The GPU
rasterizes geometry, resolves depth and shades the scene a second time.
The output order is midpoint, then current tick. The two samples have
separate TAA histories. The optical-flow shaders stay off in this mode.
The midpoint reuses the reflection cube faces rendered on the same
tick. Those offscreen passes have neither a midpoint transform nor
TAA jitter. Their attachment and state changes still run in order.

Simulation, input, audio and cabinet packets still run once per tick.
The HUD, effects and vertex animations can retain 60 Hz timing. Unmatched
meshes use the current transform. On the first tick or a camera cut,
both TAA histories reset. Both passes use the new pose with different
subpixel offsets. There is no motion between poses on those ticks.
An incomplete recording can still skip the extra presentation.

Each split seat renders half a 4K frame. Both seats prepare their SDR
swap chains during loading. At the start of double cadence the two
processes agree on a first deadline using their shared QPC clock.
The wait for the other seat is bounded to one arcade tick. With VSync
off, the native presentation worker batches the second back-buffer copy with
Present. Solo allows 67 ms at the loading transition for the next
scene to start rendering while the first frame pair is queued. This
one-time startup allowance does not skip any frames or ticks.
The final solo TAA pass can sample the original full-resolution
24-bit depth texture directly. Unsupported attachments use a copy.

## Verification

Use the hidden driving probe with OR2_PROBE, OR2_QA_CFG, OR2_TEST,
OR2_DRIVE and OR2_NATIVE120 enabled. Set OR2_MOTION_LOG to a separate CSV
for each seat and save stderr beside it with the same stem and a .log
extension. Keep the two seats on the same pair identifier. Use OR2_FULL
in split tests. For identical test lengths set OR2_EXIT_PACKET to
the same link packet on both seats, before the local frame limits.
Run on the capture machine after the processes exit.

```text
python src/check_native120.py --strict solo.csv
python src/check_native120.py --strict p1.csv p2.csv
```

The check reports the whole timed race sample, including the first
frame pair. It checks geometry counters, timer, score and packet
identity, and verifies that the two cabinets used the same packet
sequence. For uninterrupted 4K TAA Strong driving tests, `--strict`
also checks the DXGI counter, both draws on every tick, average rates
within 0.1 Hz of 60 and 120, p99 below 9 ms and no interval at or above
12.5 ms. These are regression thresholds. Inspect the reported worst
interval against the 8.33 ms frame budget as well. Leave out `--strict`
when measuring overhead from screenshots or testing other settings.

Intervals are measured between returns from Present. OR2_CLOCK_DETAILS
also logs the call times to isolate time inside the driver. A hidden run
cannot verify physical scanout or tearing.
