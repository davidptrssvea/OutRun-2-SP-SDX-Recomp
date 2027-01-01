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

Simulation, input, audio and cabinet packets still run once per tick.
The HUD, effects and vertex animations can retain 60 Hz timing. Unmatched
meshes use the current transform. Camera cuts and incomplete recordings
can skip the extra presentation. Each split seat renders half a 4K frame.

## Verification

Use the hidden driving probe with OR2_PROBE, OR2_QA_CFG, OR2_TEST,
OR2_DRIVE and OR2_NATIVE120 enabled. Set OR2_MOTION_LOG to a separate CSV
for each seat and save stderr beside it with the same stem and a .log
extension. Keep the two seats on the same pair identifier. Use OR2_FULL
in split tests. Run on the capture machine after the processes exit.

```text
python src/check_native120.py solo.csv
python src/check_native120.py p1.csv p2.csv
```

The check reports the whole timed race sample, including the first
single frames. It checks geometry counters, timer, score and packet
identity, and verifies that the two cabinets used the same packet
sequence. Intervals are times between host submissions. A hidden run
cannot verify physical scanout or tearing.
