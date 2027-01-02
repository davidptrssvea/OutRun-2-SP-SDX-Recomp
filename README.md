# OutRun 2 SP SDX • Portable kit

An unofficial Windows x64 port for the SDX 1.003 revision. This kit ships no game executable, generated game code, graphics, audio, saves or other original game files. You supply an extracted copy of the supported game. The installer reads that copy, validates 2,063 files and creates a separate local installation.

## Verifying Windows downloads

Microsoft Defender SmartScreen may warn about a new or unsigned build. Download from [this project's Releases](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/releases). In PowerShell, run `Get-FileHash .\YOUR-FILE -Algorithm SHA256` with the actual filename and compare it with the matching SHA-256 entry. If it differs, do not run the file.

For files with a GitHub build attestation, use `gh attestation verify .\YOUR-FILE -R davidptrssvea/OutRun-2-SP-SDX-Recomp` and check the reported workflow and revision. Older releases may have checksums only. Neither check is a Windows publisher signature or a guarantee of safety.

## RC5 Fix 3

* **Input test** in Single Player. Press **T** or go to **Pit stop → Arcade settings → Input test**. Turn the wheel, press the pedals and try the mapped buttons. The bars and switch lights show the active driver's inputs without adding credits or shifting the car. **Esc** or **B** returns.
* **Calibration settings** in the same menu shows a live preview. Adjust wheel range and steering/pedal dead zones for the selected wheel profile, or tune gamepad stick, dead zone, steering sensitivity and keyboard ramp. Choose **Save** on this page to keep the changes. **Esc** or **B** discards them. Capture the full axis endpoints and choose separate USB pedals with **W** in the launcher.
* **Local-only tool preparation**. If Windows cannot reach a certificate revocation server, run `Prepare-Offline.cmd /local` from a terminal in the kit directory. This checks Offline and local MSYS2 package caches without starting a download. You can supply an extra package folder after /local. Save any missing archives listed in **Local/Download-tools.html** into **Offline** and repeat. Normal preparation now checks the entire cache before attempting any downloads.

## RC5 Fix 2

**Single Player operator controls.** Press **T** for Arcade settings, **S** to move down, and **T** to select. Arrows, Enter and the controller still work. Save with **Apply settings**. In the pause menu, **Keyboard** lets you rebind Test and Service. Existing driving bindings have priority on upgrade. Outside the menu Service sends the arcade service input. On a PC the Test key opens this panel because the cabinet's separate SegaBoot program is unavailable.

* Enable **15 continuous courses** before the next game mode selection. The two extra choices are on the right, for OutRun and Time Attack. **Original** keeps the arcade assignment. Linked play is unchanged.
* Set **Attract sound** to Original, Off or On for the next demo sequence.
* **Offline installation** can reuse exact package matches from the standard C: or D: MSYS2 pacman cache. If preparation fails, open **Local/Download-tools.html**. It lists missing or mismatched archives with their official links and SHA-256 values. Save them in **Offline** beside **Start.exe**, then rerun **Prepare-Offline.cmd**. To get the list directly, run `Start.exe --list-tools`. To use another cache, drop the package folder on **Prepare-Offline.cmd**. No system toolchain is modified.
* **Radeon credits test**. The compatibility renderer uses a framebuffer copy for the animated credits inset. Please include the `[credits]` lines from Local/runtime.log in reports.

## RC5 Fix 1

* **Offline setup** for machines where Windows cannot reach a certificate revocation server. Extract the portable ZIP on a Windows PC with working downloads and run **Prepare-Offline.cmd** (or run `Start.exe --download-tools`). After verification, copy the complete **Offline** folder next to **Start.exe** on the gaming PC. Run **Start.exe** there and select your own extracted game. Setup checks the pinned SHA-256 hashes again and skips network downloads. To resume an interrupted transfer, run the preparation step again. Move **Offline** away to return to online setup.
* **Graphics**. Revised TAA Strong edge filtering and sun rays, plus an experimental fix for the black credits inset on AMD. See issue #1 for hardware testing.
* **Split Screen**. If the track disappears, save both `Local/versus-p1.log` and `Local/versus-p2.log` before starting another race. Include the layout and the race timer shown when it happened.

### Included T300RS preset

This kit opens at the live input preview for a fresh Thrustmaster T300RS setup matching USB 044f:b66e, four axes, thirteen buttons and one hat. It includes the steering and pedal calibration, seven assigned wheel buttons and TH8A gears 1–6 from the setup shared in [issue #4](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/4#issuecomment-8133468689). Two radio shortcuts were unassigned in that setup. Pedals connect to the wheel base. The TH8A is optional.

1. Extract into a fresh folder and run **Start.exe** with your own SDX 1.003 files. Leave your old installation in place.
2. On the first wheel preview, check centre, both steering stops, accelerator and brake. **R** restarts calibration if needed. **B** edits the buttons. **Esc** cancels without saving.
3. Game FFB starts off. **Enter** saves the profile. For a force test, start with low driver strength and tap **F** once for 5% before saving. **F8** cuts game forces. Existing saved setups take priority. Other wheel layouts keep the regular setup wizard.

## Wheel Test 09 · Compare wheel feedback from the pause menu

Install **SDX-Portable-win64-0.8.0-rc5-fix3.zip** in a fresh folder and keep 08 for comparison. Start with **Start.exe**, supply your own game files, then press **W** in the launcher. Centre the wheel, calibrate the axes and check the pedal meters with forces off. Press **F** to cycle Off, 5%, 10% and 20%. Save with **Enter**. Keep the driver at a low setting and begin at **5%** in the game. **F8** cuts game output for the session. Stop immediately if the wheel pulls away from centre.

Open **Pause → Drivers & feedback → FFB method & setup**. Select a method and **Apply settings**. Back cancels edits on this page. With no saved method, recognised Logitech and Thrustmaster profiles start on **Enhanced**. Other profiles start on Classic. A saved method, including Classic, takes priority across the installation. Choosing a method leaves the launcher force limit unchanged.

### What to try in 09

* **Compare methods** opens a table for Classic, Enhanced and Direct Drive. Left and right select a candidate. Choose **Test spring** or **Test vibration** to request a short effect. **Esc** restores the applied method. **Use in setup** copies the candidate into the draft. Select **Apply settings** to keep it. The table shows the initial driver response for each test. Only the person holding the wheel can confirm direction and strength.
* **Centring strength** scales the driving spring independently of FFB boost from 50% to 200% in steps of 25%. Try 100% and 125% on the same bend. The menu tests stay fixed for comparison. Strong signals share the available output limit with the other effects.
* The gold status line shows the applied method and device state. Pending changes appear separately. Steering-axis motion cannot move the selection in the feedback pages.
* In Physics and Combined, Enhanced and Direct Drive distinguish single-wheel and double-wheel kerb contact. Short contacts decay over 90 ms so the feedback thread can pick them up. Report the course, location and speed for any missed kerb.
* New T300RS, G29, G920, G923 and RS50 setups offer suggested button layouts for supported IDs. On the calibrated wheel screen press **M** to load the preset or **B** for manual binding. Verify buttons with your rim and driver, then press **Enter** to save. Existing bindings remain in place until edited.

| FFB method | What the game sends |
| --- | --- |
| Classic | The Wheel Test 07 SDL path with separate spring, damper, constant and vibration effects where supported. |
| Enhanced | A software spring and velocity-sensitive damping through SDL constant force. Vibration uses a sine effect when available and mixes into the constant effect otherwise. Try this first if the old spring felt weak. |
| Direct Drive | A single signed force signal including road vibration, sent through Windows DirectInput. This method can also work on gear or belt wheels. |

Direct Drive requires a recognised USB ID, unambiguous device selection, calibrated X steering, one X actuator, foreground exclusive access and a finite constant effect. The app checks steering against SDL. If the driver cannot meet the requirements, check **Local/runtime.log** and select Enhanced or Classic. A fault that cuts output requires a restart. No vendor-specific TrueForce or SDK effects are used.

### MOZA R12 and Logitech RS50

Wheel Test 09 retains the Logitech RS50 profile and a third R12 USB ID. Select native PC mode on your wheel before opening the launcher. In **W**, select the base with **Tab**. Use **J** for separate pedals and **K** for a separate shifter. These can be from other manufacturers. Only the calibrated wheel receives game forces. The launcher scan report in `Local/Wheel-check.txt` identifies the profile and USB eligibility.

| Base | Output identification |
| --- | --- |
| MOZA R12 | 346e:0006, 346e:0016, 346e:001c |
| Logitech RS50 | 046d:c276 in native mode. Shared 046d:c272 is accepted only with an RS50 product name. |

The RS50 start-up and console IDs, name-only R12 matches and duplicate devices with an indistinguishable SDL GUID stay input-only. Reconnect in native PC mode, rescan, and check the IDs. The [LibreCorsa hardware table](https://docs.librecorsa.org/porting/wheel-hardware/) and [RS50 protocol notes](https://github.com/mescon/logitech-trueforce-linux-driver/blob/master/docs/PROTOCOL_SPECIFICATION.md) describe the USB variants. Both bases have been simulated. Hardware testing of this revision is pending.

### Adjust the wheel

* **FFB boost** lifts light driving forces on all three methods. Start at the original 100%, then compare 125% on the same bend with the same launcher limit. Steps go up to 200%. The boost tapers off as the signal approaches the limit. The limit, pause tests and selection clicks stay unchanged. **Apply settings** saves this game-wide setting. Return to 100% before comparing different wheels.
* **Wheel rotation** sets the full travel used to estimate steering angle. Match your driver setting. Auto assumes 1080° for a recognised T300 and 900° otherwise. The angle display includes calibration and dead zone. This setting leaves the hardware range unchanged.
* **Minimum force** compensates for weak forces near centre. It ramps from zero and is a percentage of the selected limit. Auto uses 15% for recognised Logitech G25/G27/G29/G920/G923, 5% for T150/T248/T300 and zero otherwise. Use zero for direct drive bases.
* **Dynamic centring** offers Normal, Light, Sport and Off. In Physics the return force builds with speed and follows counter-steer in a drift. Damping can remain when the spring is off.
* **Road surface** controls kerbs, rough ground and road edges. **Collision** controls impacts including wall contact. With Enhanced and Direct Drive, the game estimates impact direction from a cabinet knock if available, then slide, road edge or steering. A head-on hit can vibrate without a directional pull.
* The gold line shows the applied method, command limit and last driver status. The line below shows peak requests for the drive or test. These are command values. Only a physical test can confirm torque and direction. The driver may apply its own centring even with game forces off.

### MOZA R12 and CRP2

This is an experimental profile. Virtual SDL tests cover steering, pedal calibration, saved profiles and reconnects. Physical steering, brake feel and force feedback still need a hardware test.

1. Check both pedals in [MOZA Pit House](https://support.mozaracing.com/en/support/solutions/articles/70000668979-moza-crp2-pedals-support). Use one connection for the pedals. Connect them directly to the PC by USB, or use the base if Windows exposes independent throttle and brake axes there.
2. Open **Start.exe** and press **W**. Check that the selected wheel is **MOZA R12**. A new profile automatically selects a single recognised USB pedal set. Some devices report **MOZA CRP family**. Use **J** to change the source. If two devices share an identical ID, disconnect the extra set before calibrating.
3. Release both pedals, centre the wheel and follow the steering prompts. Press the throttle fully when prompted, then release it before capturing the brake. Use the pressure you normally want for full braking. Check each live meter independently and press **Enter** to save. Slots **1**, **2** and **3** let you keep separate calibrations.
4. Start with force feedback **Off**. If the R12 is recognised only by name, forces stay disabled. After a USB reconnect, release the pedals before using them again.

If the setup fails, include the device names and USB IDs from the wheel check and the relevant `[wheel]` lines. Developers with MinGW-w64 and SDL2 can run `python src/check_moza.py` with the physical RS50, R12 and CRP disconnected.

### A short A/B drive

Choose Single Player and leave **Wheel feedback** at **Physics**. Use **Test vibration** and **Test spring** in **Drivers & feedback**. Hold the rim slightly off centre for the spring. Vibration and the Classic spring last up to 150 ms. Software spring tests follow your steering for up to 600 ms. Test requests are limited to 5% or the lower game limit. A Classic spring slope can feel very light near neutral.

Drive a gentle bend and cross a road edge. Repeat with the next **FFB method** at the same game and driver limits. **Wheel tuning** remains independent. Base, Centre, Road and Both adjust the response in Physics and Combined. Auto picks Both for recognised G29/G920/G923/T300 IDs and Base otherwise. **Wheel feedback** selects the source. Original and Combined may need a restart to initialise the cabinet boards.

Report your wheel, driver version, steering range, selected method, limit, spring direction and whether the two tests and road edge were perceptible. Copy only the `[wheel]` lines from `Local/runtime.log` before the next launch. Check that the first line identifies Wheel Test 09. Keep private paths, full logs, game files and `Local` off GitHub.

Hardware comparisons are pending. With MinGW-w64 and SDL2 headers on Windows, run `python src/check_wheel.py` for the mock SDL and DirectInput tests. They exercise limits, direction, driver faults, focus loss and expiry without game files or a physical wheel.

## V-Sync

V-Sync is on by default. To change it while playing, choose **Pause → Graphics → V-Sync → Apply settings**. In Split Screen, choose **Pause → Frame rate & benchmark → V-Sync → Apply settings**. One setting controls both views. The choice is saved in `Local/OutRun.ini` as `vsync=1` (on) or `vsync=0` (off). No restart is required.

For a 60 Hz display, start with **Frame rate 60 Hz** and **V-Sync On**. The frame limit sets the target speed. V-Sync asks OpenGL or DXGI to present at the display refresh. If tearing persists, check the refresh rate in Windows and let the application control sync in the graphics driver profile for `Local/win64/or2.exe`. The start menu and launcher use separate executables. To see the experimental 120 Hz output, select a display mode of at least 120 Hz.

This build includes the graphics and wheel changes below. The optional NVIDIA bridge remains a local add-on. Use a fresh folder and keep your previous installation until you have tested your display.

## Optional DLAA

Choose **Single Player → Pause → Graphics → Anti-aliasing → NVIDIA DLAA → Apply settings**. Use **3840 × 2160** for native 4K. The first activation can take several seconds. The race runs at the selected resolution with no upscaling. The HUD, CRT filter and any 120 Hz presentation step come later. Select **SMAA Ultra** to return to spatial AA.

This experimental path needs an RTX GPU, the NVIDIA OpenGL driver with WGL/D3D11 sharing and the optional local NGX bridge. Split screen and an unavailable bridge use SMAA Ultra. The regular game build needs no NVIDIA SDK. The bridge and NVIDIA files are excluded from the source and portable kits.

Camera reprojection uses scene depth. Visible opaque car and traffic parts also use the last matched model pose. A camera cut or missing frame clears history. Unmatched LOD transitions, particles and transparent surfaces can still show temporal artifacts.

To build the optional bridge after local installation, obtain the [NVIDIA DLSS SDK](https://github.com/NVIDIA/DLSS/tree/9981c6350dc58c0ce21f024fd65e31e851c31689) separately and review its terms. From an x64 Visual Studio developer prompt at the kit root run `python src/dlaa/build.py "C:\path\to\DLSS"`. This installs the bridge, the release library and its license in `Local/DLAA` for local use. Close the game first.

## Graphics updates

Wheel Test 09 includes the following graphics updates.

- **Graphics → Anti-aliasing → SMAA Ultra** uses color edges and a longer diagonal and horizontal search. It processes each frame independently before the HUD. SMAA 1x and all three TAA levels remain available. Choose **Apply settings** to save.
- **Deluxe graphics → Enhanced water → High** keeps the stage colors and adds moving reflections and highlights.
- **CRT shaders** use a pixel-aligned phosphor pattern with subtler scanlines at 4K. Try **Sharp CRT** for an aperture grille, **Arcade CRT** for a staggered pattern or **DX 46"** for softer projection. Intensity zero bypasses the filter.
- **Traffic shadows** use a higher resolution depth atlas, up to 4096 × 2048 at 4K. The separate player car shadow controls still work as before.

## Set up your rig

**Paddles and a separate USB shifter** can now work together. In **W → B**, bind Shift up and Shift down first. A conflict names the old action. Press the same button again to move it, choose a different button, or press Enter to leave the current action empty. Previous and Next track change the music while driving.

For an H-pattern shifter such as a TH8A on USB, open the preview, press **K** until the correct device appears, then **H**. Engage positions 1 through 6 in order, returning to neutral between them. Press Enter at the preview to save. Choose **MT** and put the lever in neutral before driving and after a pause or reconnect. Paddles work in neutral. Holding a mapped position takes over and requests ordinary shifts towards that gear. The car can reject a shift. Neutral here hands control back to the paddles. There is no clutch, reverse or seventh gear mapping. Tested with simulated inputs. Physical checks are welcome in [#4](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/4).

| Family | Experimental presets |
| --- | --- |
| Logitech | G25, G27, G29, G920, G923, Driving Force GT |
| Thrustmaster | T150, TMX, T248, T300RS / GT |
| MOZA | R3, R5, R9, R12 and CRP2 pedals (experimental) |
| Fanatec | CSL DD and GT DD Pro share the DD preset |
| Turtle Beach | VelocityOne Race KD3 by Windows product name |
| Universal | Tab cycles devices, including unrecognised wheels. Steering, buttons and pedals only. |

Use one wheel at a time. Presets start with forces off. These are starting values for tuning, not manufacturer calibrations. Driver mode and firmware can change the name and ID. Check input in joy.cpl first. For a KD3 use the [PC setup instructions](https://support.turtlebeach.com/s/article/velocityone-race-kd3-setup-firmware-update?co=en_US&language=en_US). If your device is missing, press **W**, then **Tab** to pick it manually. Tab discards unsaved edits when changing devices. Avoid selecting an ordinary gamepad as a wheel.

| In Wheel setup | Action |
| --- | --- |
| J | Cycle pedal devices before calibration. Changing source restarts calibration. Stop at the wheel base for built-in pedals. For a separate USB unit, select its name and use both pedals on that unit. |
| B | From the preview bind Start / pause, Select / View, Back, extra pause, upshift, downshift, coin and both track controls. Enter skips and clears an action. Esc ends binding. Enter again saves. |
| K, then S | At the preview choose a USB shifter, then teach two distinct buttons for sequential shifts. |
| K, then H | Teach six distinct H-pattern positions. Esc cancels setup. Delete clears the shifter at the preview. |
| T | At the preview use arrows to adjust range, steering and pedal dead zones, centring, damping and FFB limit. Enter or Esc returns to the preview. 50% range reaches full in-game lock halfway through the calibrated travel. Mechanical stops and driver rotation remain unchanged. |
| E | Export this preview to Local\Wheel-share.txt, replacing any previous export. This contains calibration, button numbers, seat and tuning. No device GUIDs, personal paths, game files or enabled forces are shared. |
| I | Import Local\Wheel-share.txt into the selected draft on a matching model and pedal connection type. Select your USB devices locally. Review the meters and bindings. Enter at the preview saves, Esc cancels. Different rims or drivers may require recalibration. |

To share a setup on GitHub, post only the contents of Wheel-share.txt with your model, wheel mode and pedal connection. Never post the Local folder. The game reads the previous test formats as well. Keep a backup before saving because older tests cannot read the new format.

**Audio and graphics** — The mixer now follows signed pitch changes in engine layers and interpolates fractional sample positions. On the music screen hold Brake and shift up or down for sound balance. Default Xbox controls are LT and D-pad up/down. Keyboard defaults are Down Arrow and Z/X. The pause menu also has an Audio mixer. On AMD hardware the standard pause panel tries a direct framebuffer copy for single-sample output. Check for the [pause] panel blit line in the runtime log. Feedback on physical AMD systems is welcome in [#1](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/1).

### Logitech force feedback test

When game forces are enabled, the G920 and G923 now try an explicit X direction on devices reporting exactly one force axis. Multi-axis devices keep the steering selector. The game waits until both required effects and the worker are available before requesting that driver centring be turned off. It checks for effects that go idle during playback. Forces still start disabled on new profiles. The maximum setting remains 20%.

To report a wheel that feels light, share only the `[wheel]` lines from Local\runtime.log after a Single Player run. The log shows the chosen axis, driver status and peak requests after the output limit. These values cannot measure the physical torque. The first test setting is 5%. F8 cuts game forces for this session.

### Sound, motion and optional local sprites

* **Audio mixer → Tyre skid** changes the player's skid sound relative to Effects. The default is 100%. To isolate sounds at the start line, try 0%, apply and restart the race. Road, engine and music have separate playback paths.
* **Graphics → Frame rate** shows the last count of intermediate frames generated per 120 race ticks. The log also records the detected refresh rate. This measures interpolation activity only. A 120 Hz display mode still uses 60 simulation ticks per second. Single Player can now start interpolating as soon as two consecutive race images are available on an active SDR swap chain.
* **Deluxe graphics → Advanced graphics → Scene detail → Edge motion blur** adds speed-dependent blur near the sides of the scene before the HUD. Choose Off (default), Light or Strong.
* **Experimental sprite support** recognises 13 specific sheets from the [OR2006Sprites layout by Sonic-TV](https://github.com/Sonic-TV/OR2006Sprites). With the game closed, copy the desired folders from a separately obtained Release directory into `Local\Sprites`, preserving folder names. One example is the F50 meter at `Local\Sprites\spr_sprani_meter_f50_xst\A2721BAF_128x128.dds`. The list covers ten meter sheets, two common sheets and one loading sheet. Other sheets keep their arcade artwork. Rename the Sprites directory and restart to disable.
* The loader recognises legacy DDS DXT1/3/5 and 32-bit RGBA/BGRA with alpha at 1×, 2×, 4× or 8× (up to 4096 px). It uses the top level only. Check `[sprites]` lines in Local\runtime.log. Atlas coordinates were compared and synthetic files tested. The actual pack still needs visual checks. No replacement artwork is bundled.

**T300RS quick start** — Use the [Thrustmaster PC driver](https://support.thrustmaster.com/en/product/t300rs-en/) and connect the T3PA pedals to the wheel base. Check that the wheel and both pedals respond in Windows before opening Start.exe. For your first drive, disconnect other gamepads, use a fresh installation folder and leave force feedback off.

**Calibrate** — Press W at the game menu. Cycle each pedal once and release it. With Enter, capture centre, left, right, full accelerator and full brake in order. Release the other pedal before each reading. Leave the clutch alone. Check that the bars return to zero. Press B to map Start, View, pause, paddles, coin and music controls. Press Enter to skip a button or Esc to end button assignment. Save with Enter at the preview.

**Three profiles per wheel** — In Wheel setup, press **1**, **2** or **3** (keyboard or number pad) to switch. Each slot stores the steering range, pedal calibration, wheel buttons, shifter, Split Screen seat and force limit. Selecting an empty slot from the preview copies the current setup with forces off. Press R to recalibrate from scratch. Enter at the preview saves only the selected slot and makes it the next default for this wheel. Esc returns without saving. Switching is available between sessions at the start menu. These slots are separate from Driver Profiles.

**Optional TH8A** — For a separate [USB connection on PC](https://support.thrustmaster.com/en/kb/1735-en/), use sequential mode. Press S at the calibration preview, move the lever for upshift, return to neutral, then move it for downshift. Return to neutral and press Enter to save. Delete clears the lever mapping. If the lever sends buttons through the wheel base, use B instead. Choose manual transmission in the game. Paddles and the USB lever can both be mapped. Two positions on an H gate can also be assigned as up and down. This build offers sequential shifts only. Use J for standalone USB pedal adapters that report axes. Clutch simulation is outside this test.

**Feedback** — Please [report T300RS results in #4](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/4). Include your wheel mode, driver version and how the pedals and shifter are connected. If a device is missing, open Wheel setup and share the contents of Local/Wheel-check.txt after reviewing it. Do not share game files or the Local folder.

**Português do Brasil** · [Guia de instalação e calibração](LEIA-ME-G923.txt)

Extract into a new folder. Keep your regular RC4 installation separate. This experimental build supports one wheel at a time. Please report Logitech findings in [issue #5](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/5).

Launch with **Start.exe**. Connect one wheel before opening the menu. **Wheel setup** (W) detects steering and pedals, including inverted or combined axes. Capture each position with Enter. Press B to bind buttons and paddles, P to choose the split-screen seat with a second gamepad, then Enter to save. With a keyboard as Player 2 the wheel is always Player 1. The setup guide's XInput indicator is for gamepads.

Wheel forces default to **off**. In the calibration preview press F to cycle the software limit (off, 5%, 10%, 20%). This is a limit on game requests, not a physical torque measurement. F8 cuts the game's effects for this game process. Start with steering only. Recalibrate with R if the axes look wrong. Hardware testing is pending. Press Enter to rescan if the wheel is missing. Each Wheel setup scan writes a short local report to `Local\Wheel-check.txt`. It records the SDL version, device count, vendor and product IDs, model matches, gamepad detection and selected input counts. It contains no serial numbers or device paths. No report is uploaded automatically.

This test is based on antonioneves69's PRs #2 and #3 at 88adf65. The new calibration, seat handling and output safeguards are local changes. Preserve all license notices. Keep the configured Local directory private.

## 0.8.0-rc4

* Select **TAA Light**, **TAA Balanced** or **TAA Strong** under **Anti-aliasing** in the pause menu. This release also adjusts bright coastal surfaces and the way distant shadows appear.
* Press **Start** on the controller during a race to pause. Settings use smaller type and consistent styling for long profile names.
* The 120 Hz presentation path now prepares shaders during loading and reduces work at the starting line. Horizontal and vertical Split Screen share CRT processing for each pair of frames on supported hardware. The 4K shadow filter retains its sample pattern.
* For 4K Split Screen, choose **2160p** and **120 Hz** on a suitable display. The two views share one 3840 x 2160 output. Interpolation adds a display frame between simulation steps. Performance depends on your hardware, driver and display mode.

## First drive

1. Extract the **Portable-win64** ZIP to a writable local folder such as `D:\Arcade\SDX`. Long local paths, spaces and Unicode folder names work. Keep Start.exe, SetupHost.exe and SetupHost.exe.config together. If Windows refuses to start the EXE from a deep folder, copy just Start.exe to your desktop, open the copy and select your installed SDX folder. Keep the installation outside your game dump.
2. Run **Start.exe**. Select your extracted `or2g`, `disk0` or `Jennifer` folder. Choose **Verify**. The expected file is `disk0\Jennifer\Jennifer_VGA`, SHA-256 `08f8c25f1cfa76f5b413d57eff5a2cb38e875f459ef2d99a6d3ed9a1628f3725`. Disc images, archives and other revisions are unsupported. Restore any named missing or modified file from the same revision.
3. Pick your display, graphics profile, internal resolution and 60 or 120 Hz. Move a stick, press a trigger or use the arrow keys to check input. The guide tests up to two XInput controllers. The game uses SDL2.
4. Choose **Build & install**. Allow several minutes. The kit downloads about 117 MB of pinned MSYS2 packages, verifies every archive and compiles locally. No admin rights or preinstalled compiler, CMake, Git or Python needed. Your dump stays on your computer. Temporary tools and generated files are removed after the build.
5. Choose **Run benchmark** for an automatic Single Player drive, or **Save & play**. Future launches of **Start.exe** open Single Player and Split Screen from the same menu. Hold Shift while launching to reopen setup. You can also use **Setup.cmd**.

## Requirements

Use a recent x64 Windows 11 installation with .NET Framework 4.8, the system curl and tar with Zstandard support, a current graphics driver with an OpenGL 4.5 or newer compatibility profile and ARB fragment program support, and at least 3.2 GB free for setup. Internet access is needed for the initial build and rebuilds unless a verified package cache is supplied. The release is unsigned. Verify the archive checksum before running. Keep Windows security protections enabled.

## Graphics compatibility

The setup guide checks the driver after installing from the guide, before opening the game menu and before a benchmark. It also checks the actual rendering context at startup. Hold Shift while opening Start.exe to reopen setup after a failed check. Install the latest manufacturer driver if Windows is using Microsoft Basic Display Adapter.

The renderer chooses capabilities automatically. Drivers with complete NVIDIA vertex program support retain the original path. On other drivers, including compatible AMD and Intel drivers, the runtime translates the local vertex programs in memory to ARB vertex programs, adapts fragment program syntax and uses core OpenGL occlusion queries. This requires ARB vertex programs and at least 215 environment parameter slots. No shader files from the game are included. A driver version alone cannot establish compatibility.

The alternate path has been exercised on Mesa llvmpipe and on NVIDIA hardware. Physical AMD and Intel cards still need testing. For a graphics report include the GPU, driver version and the lines beginning with `[graphics]` from Local/setup.log. Remove private paths before sharing.

## Headset and 3D screen

**Display** on the start menu picks how Single Player is shown, and is remembered. **VR headset** plays on an OpenXR headset connected to the PC: races are in 3D around you, with head tracking, and menus appear on a screen in front of you. **3D screen** shows a side by side picture for a 3D display. **Flat** is the usual picture, and what Split Screen always uses. Start-VR.cmd and Start-3D.cmd open the start menu with that mode already picked.

* Install and build the kit as usual first. Set your headset's software as the active OpenXR runtime and connect it before starting.
* The **View** button changes between **Exterior**, **Interior**, **Dash** and **Front of car**. A click of the right stick is the game's own View button. The four views need the game's normal camera behind the car.
* Pause a race and choose **VR seat & camera**, then **Adjust VR seat**. The race stands still while you move the seat and look around. Each car keeps its own positions in Local/vr-seat.txt.
* In the car, the driver and passenger get modelled hands, lower legs and shoes, which the game leaves out. **Hands & feet** on the same page turns them off. On a 3D screen, **3D, camera & Photo Mode** has the **3D strength**.
* The headset's controllers can drive too: triggers for gas and brake, left stick to steer, right stick up and down (or the grips) for gears and left and right for the music track, A for the view, B for Start, X for a coin and Y for Pit stop. With **VR wheel steering** on, hold both like a steering wheel; **Turn for full lock** sets how far to turn, and pressing the left stick switches it while driving. They shake with drifts, bumps and crashes unless **VR controller rumble** is off. Pads, wheels and the keyboard work as before.
* **Input test** and **Calibration settings** under Arcade settings show the headset's controllers too, including VR wheel steering.
* Press **Home** to recentre.
* Some enhanced effects are off in both modes: ambient occlusion, reflections, shadow maps, edge motion blur, sharper traffic shadows, TAA and NVIDIA DLAA. V-Sync is not used with a headset.
* Click both sticks, or press **Insert**, to save a picture of each eye and list its effects in Local/runtime.log. Include these when something looks doubled or out of place.

Tested on a Meta Quest 3 through Virtual Desktop's OpenXR runtime with a GeForce GTX 1080 Ti. Other headsets, OpenXR runtimes and graphics cards have not been tried. Scenery far behind you can be missing, because the game only draws what lies ahead.

## Steering wheels

A force feedback wheel gets forces worked out from the car: centring that grows with speed, counter-steer in a drift, kerbs and grass, engine shake, gear changes and impacts. Set them under **Drivers & feedback** in the pause menu. **Steering force** sets the centring, damping and counter-steer. **Vibration master** sets the road, engine, gear change and impact effects. **Drift**, **Road surface**, **Gear shift** and **Collision** adjust them one by one. Set **Steering force** and **Vibration master** to 0% to turn wheel forces off. Test it with **Test vibration**.

**Wheel feedback** on the same page selects the source of the forces:

* **Physics** is the description above, with a notch in the menus for each choice. This is the default.
* **Original** plays what the game sends to the wheel boards of its SDX cabinet: a spring and damper that follow the speed, and its own kerbs, knocks and hits. **Steering force**, **Vibration master**, **Road surface** and **Collision** scale it. **Drift** and **Gear shift** do not apply.
* **Combined** is Physics with the game's kerbs and knocks on top.

Original and Combined need a restart the first time, because the game starts its wheel boards while it boots. If that start-up fails, the game goes on with Physics. The lines beginning with `[board]` and `[wheel]` in Local/runtime.log say what happened.

* Wheel setup creates a local SDL mapping after calibration. Start with the wheel centred and both pedals released. Capture each position with Enter and confirm the preview before saving. For the first test use Single Player with other controllers disconnected.
* Classic requires constant force and a hardware spring. Enhanced requires constant force. Other controllers keep normal vibration.

Single Player and Split Screen have been exercised with virtual devices. Physical wheel testing is pending. Start with low strengths and keep your hands clear of the spokes.

## Your local copy

Everything created during use stays under **Local**. Move the entire extracted folder while the game is closed. Make one shortcut to Start.exe. Recreate that shortcut after moving if necessary.

* **Local/OutRun.ini** and **Local/display.txt** store your preferences. **Local/Backups** contains settings snapshots. Restore settings loads the previous snapshot and saves your current settings first.
* The launcher, driver profiles, records, ghost runs, photos and custom music all live under Local. Put your own music in **Local/Custom Radio**. The pause menu contains graphics, controls, sound, arcade settings, camera, photo and Time Attack options.
* The setup benchmark applies the selected settings, uses isolated test records and reports average presentation rate and p99 interval for a short driving sample. It cannot certify sustained performance over a full race. 120 Hz adds interpolated frames where supported. Simulation remains at 60 ticks per second.
* Keep this hardware test separate from the regular release. Retain the original installation and your backups.
* After a move or update, hold Shift while starting the kit. Leave the game folder field empty and choose **Verify**. The guide checks the local game files, required runtime files and settings. If it reports invalid settings, back up your INI and restore a known good snapshot before applying changes.
* Keep Local private. **Never upload a configured installation**. Use the source ZIP for a repository and attach the clean portable ZIP to a release. See [BUILD.md](BUILD.md) and [NOTICE.md](NOTICE.md).
