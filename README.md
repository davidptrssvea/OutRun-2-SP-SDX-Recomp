# OutRun 2 SP SDX • Portable kit

An unofficial Windows x64 port for the SDX 1.003 revision. This kit ships no game executable, generated game code, graphics, audio, saves or other original game files. You supply an extracted copy of the supported game. The installer reads that copy, validates 2,063 files and creates a separate local installation.

## RC9 · Windows x64

Download **SDX-Portable-win64-0.8.0-rc9.zip** to play. See [First drive](#first-drive) for setup.

* **Wide displays** add 5120 x 2160 and an experimental 7680 x 1440 preset in Single Player. For three monitors, choose Windowed and use your window manager to span one client area across the displays. This is a single wide camera. Selection menus stay centred at 16:9.
* **Controls** let you bind B/Circle and right-stick up/down for shifting. Esc cancels capture. With the default bindings, A also confirms selections alongside RT. Paint cycling reverses only inside the car colour selector.
* **Random** draws from the seven songs in the selected bank and your WAV/FLAC files in Local/Custom Radio. A custom selection starts as the race begins.
* **Scene detail** adds Max for traffic and supported scenery models. It uses the best available gameplay detail on these paths. It does not import cutscene models.
* **Wheel feedback** adds an EVO Max rotation setting to match SimPro, plus a separate return-force diagnostic. The 5% game cap remains in place. Enhanced mode on R3 eases the handover from cornering to sustained countersteer.
* **Setup** installs runtime files individually and rolls back replacements if an upgrade fails.
* **120 Hz 3D** draws an extra 3D view between arcade ticks in Single Player and both Split Screen layouts. Physics and input stay at 60 Hz. Select 120 Hz 3D and TAA or SMAA on a compatible display. Active DLAA stays at 60 Hz. [How it works](NATIVE120.md)
* **Tyre smoke** fades at road intersections. Opaque lighting and shadows run before the smoke blends into the scene.
* **Verify** can restore shader line endings in the installation copy when the result matches the original checksum exactly.
* **Wheel Test 21** adds TS-PC Racer support and changes for Simucube Link, MOZA R3 and T300RS. RC9 reports include both Wheel Test 21 and 0.8.0-rc9.
* **SIMAGIC Alpha EVO Max** has an experimental profile for USB 3670:0501 with 7 axes and 216 buttons reported. Run Scan-Inputs.cmd first. Verify steering on axis 0, select the base in W and bind separate pedals manually. The Lab is limited to 2% and the game to 5% after explicit activation. Only a verified DirectInput X actuator can receive commands. Physical feedback still needs confirmation.
* **Fanatec CSL DD** in Enhanced mode retains the initial loss of grip with Tyre feel enabled and restores the Off setting's counter-steer pull during a sustained drift. Slow, intermittent contact along one wall is grouped across short gaps. Original keeps the board's impact strength.

### RC8 controls and presentation

* **Pause → Graphics → HUD layout** keeps Arcade as the default. Choose **16:9** to push the instruments towards the edges without stretching the dial or text. **HUD opacity** sets the race instruments from 0 to 100% in 10% steps. **Hide countdown** can hide the start graphics, the remaining time or both. The race clock, start sounds and time limits keep running. Select **Apply settings**. Set these options in Single Player before starting a split-screen session.
* **D-pad** left and right move through the arcade selection screens. Hold for repeat. Custom bindings take priority. Steering in a race is unchanged.
* **Photo Mode** reads the latest mouse position and applies a radial dead zone to both sticks. Centre the sticks when opening or resetting the camera. Release the mouse button to stop dragging.
* **Pause → Audio mixer → Voice playback** offers **Clear** (default) and **Original**. Clear resamples low-rate voice cues with a 12-tap filter and reduces rumble and high-frequency harshness. It does not replace dialogue assets. The Voices fader still controls volume.
* **Enhanced water** reduces excess green on the ocean material. Turn it off to compare with the arcade shader, keeping Color grading unchanged.

### Updating the portable kit

**Coming from RC6?** Close the game and back up your installation. Copy the contents of the extracted SDX-RC9 folder beside your existing Start.exe. Keep Local. Run Setup.cmd, leave the game folder blank and choose **Upgrade**. This first upgrade is manual because RC6 has no built-in updater.

**From RC7 onward**, open **F3 / Updates** in the start menu or **Check for updates** in setup. The launcher checks GitHub for standard releases and RCs once a day. Wheel tests and other experimental tags are skipped. The check sends no game files, local paths or profiles. You can turn it off. A kit with an Offline folder skips automatic checks.

Open the release notes or select **Download and install**. The updater checks the package against GitHub’s SHA-256, builds from your local game files and activates the new version after a successful install. Settings and records stay in Local. Reopen the same Start.exe when prompted. Keep the SDX-Updates folder with the kit. A future release that changes the game manifest requires a separate install.

### New in Wheel Test 21

* **TS-PC Racer** (Thrustmaster 044F:B689) is eligible for force feedback in both Wheel Setup and FFB Lab. Calibrate steering, pedals and buttons manually. New profiles start with output off. Test with low driver strength and confirm that the wheel returns towards centre. Report your driver version and USB ID if the wheel is missing.
* **Collision force** in **Pause → Force feedback** controls impact feedback for wheels and gamepads from 0 to 100%. Set it to zero to isolate steering and road texture. Apply to save. The audio mixer has a separate crash volume.
* **T300RS / GT** with optional arcade travel reduces outward forces near the 270° limits. Compare Original and Enhanced at low force, before and after a restart. This is a software stop. It cannot enforce a physical rotation limit.

These changes were tested with simulated devices. Feedback from owners of the actual wheels is welcome.

Extract the entire ZIP into a fresh folder, run **Start.exe** and select your own extracted SDX 1.003 files. Keep your previous installation for comparison. The portable kit includes the launcher, local build tools guide and FFB Lab. The separate FFB Lab download is only for testing a wheel without installing the game.

Race solo or play local split screen, horizontal or vertical. Try a Versus Cup with two driver profiles, chase your ghost in Time Attack, or capture a favourite corner in Photo Mode. Graphics options include 4K, a 120 Hz presentation mode and adjustable temporal anti-aliasing. Performance depends on your hardware.

### RC6 launcher update 1

The start menu now has an optional **Support my work on Ko-fi** link. Press **F2** or click the cup to open [Ko-fi](https://ko-fi.com/sveakungen) in your browser. Support helps cover software subscriptions and development time. Gameplay, wheel support and audio are unchanged.

### New in RC6

* **Pause → Audio mixer → Crash volume** adjusts collision sounds from 0 to 200% in 5% steps. At 100% you hear the new mix. Set 0% to mute impacts while keeping the tyres, engine and music. The Effects fader still sets the overall effects level. Select **Apply settings** to save for both players.
* **Arcade sound balance** puts the engine further forward. Switch to Classic or fine-tune music and engine separately. The music stream also has a fix for a periodic skip near course changes.
* **Enhanced water** retains the original reflection colours. RC6 also includes the wheel and controller changes through Wheel Test 20.

### Wheel support and tests

Open **Pause → Force feedback**. Keep the same driver settings, car, steering range and Race strength for both runs. The two choices are **Original** and **Enhanced**. The hardware interface is selected separately by the game. Stop if the direction feels wrong or the wheel moves unexpectedly.

| Wheel or test | What to try | What changed |
| --- | --- | --- |
| MOZA R3 | Compare the same paved bend in Enhanced at the same speed. Then check car selection. | The parking spring fades at speed when corner resistance is low. Peak spring load on gripped tarmac is 10% lower than in Test 20. Tyre feel unloads once in a drift. |
| All wheels | Compare Tyre feel Off and Medium in Enhanced. Check the pull through centre in a long drift. | The tyre load now stays low through centre while the simulated drift target retains more of its travel. |
| Wall and car contact | Compare a scrape with two separate contacts. Report the side of contact and direction felt. | Enhanced gives distinct wall hits priority over slide cues. Original follows the contact side on a recent confirmed wall or side hit, retaining the board magnitude. |
| Simucube 3 Pro via Link | Try quick turns. Save the wheel log if output stops. | Mismatches mute output until two fresh samples agree. The wait is up to 100 ms for same-side steering lag and 40 ms otherwise. Samples must be under 40 ms old. A failed read or timeout cuts output. The race cap remains 5%. |
| Logitech G920 and G923 | Pause and resume four times, then restart a race. Compare the same bend each time. | Simulated tests check the device binding, effect restarts and retained strength across 100 pauses per SDL path. Physical verification is pending. |
| Thrustmaster T300RS / GT | Follow the calibration steps below. In FFB Lab compare Cartesian X and DirectInput X at the same limit and 10–16% steering. | The test page shows the selected method and limit. Results show the peak command, which is not a torque measurement. |

Please report the wheel model, version, mode and Race strength, plus the specific effect you felt. Share only reviewed wheel lines or a lab report. Remove personal paths. Do not share game data.

### T300RS / GT

Use a fresh folder and keep your previous installation. The optional arcade setting is local to the selected profile. Once enabled, the wheel file uses a new format that Wheel Test 19 cannot load. Keep a backup before updating.

1. In the [Thrustmaster Control Panel](https://support.thrustmaster.com/en/product/t300rs-en/), check the total rotation angle. Close the panel. Keep force feedback off while checking steering.
2. Open **Start.exe → W**. Calibrate using the full configured travel. At the preview press **T**, highlight **T300 arcade 270°**, and select the **Base** value matching the control panel (270°, 360°, 540°, 900° or 1080°). Leave it Off for other settings. Enter returns to preview.
3. With zero steering dead zone, turning 90° should give about 67% steering. Full input is 135° either side. If the readings differ, check the calibration and base angle. Enter saves. Off restores the previous range.
4. This maps the game steering and force calculation. It cannot change the hardware stop or read the physical angle from the base. With active software feedback the last 10% adds progressive resistance within the selected budget. Keep driver torque low and stop on unexpected movement.

If a DirectInput spring fails, use the bundled FFB Lab and send one reviewed report. It now distinguishes Windows API errors from steering disagreement. A first centre reading with the rim off-centre can wait up to 40 ms at zero output. No automatic replay. Include your firmware version and driver angle separately.

**One force feedback menu.** With a wheel active, open **Pause → Force feedback**. Choose **Original** for the cabinet's own steering and impacts or **Enhanced** for steering that responds to grip, cornering and the road. Apply settings to save your choice. Older Combined profiles open in Enhanced. The game handles the hardware interface automatically, keeping compatible saved tuning.

* **MOZA R3 and Simucube Link.** Direct Drive now checks the exact axis layout. For an eligible X/Y pair it verifies a single zero-force X effect before downloading it. The lab records each actuator and the DirectInput failure or Ready line. These two devices still need physical testing.
* **Guided FFB Lab.** Close the game, secure the wheel, keep driver torque low and have the hardware stop within reach. Press Enter at centre and follow the steering guide. Choose **G** for one 15% pulse or **T** for 20%. Read the warning, release Space and wait one second. **F10** arms the pulse. Hold **Space** once within ten seconds. Release to stop. K cancels. **F2 → B** offers a lower custom pulse. Mark **Y** or **N** and save one report at the end with **S**. [Lab instructions](FFB-LAB.txt)
* **Race strength.** Adjust in 5-point steps. Confirm once above 30% for the connected wheel and profile per session. The confirmation unlocks adjustments up to 100% on eligible wheels. The game asks again after a restart or reconnection. Simucube Link retains its 5% race cap.
* **Reports.** Press **S** in FFB Lab after a failed or successful attempt. Share the reviewed **FFB-report-NNN.txt**. The input-only scan produces **FFB-input-NNN.txt**. The previous play session is kept in **Local/runtime.previous.log**, or **versus-p1.previous.log** and **versus-p2.previous.log** for split screen. Check for personal paths before sharing.
* **Car selection and restarts.** Pending reads get additional processing during car previews and race restarts. Enhanced adds gentle menu centring for the MOZA R3. DirectInput waits for matching steering samples before resuming output.
* **Starting grid.** The shadow pass now runs before tyre smoke. Please compare a standing start with shadows on and off.

### Turtle Beach VelocityOne Race KD3

Use PC mode and check for **10f5:7130**. Open **Start.exe > W**. Calibrate steering and both pedals with forces off. On our 7-axis unit the input scan showed X on axis 0, throttle on 3 and brake on 4. Both pedals rested at -32768. The driver reports 124 logical button slots. The following controls were identified on a physical KD3.

| Wheel control | Xbox action in SDX |
| --- | --- |
| A / B (1 / 2) | Confirm or change view / Back |
| X / Y (3 / 4) | Xbox X, including the photo shutter in Photo Mode / Pause |
| Left / right paddle (5 / 6) | Shift down / up |
| LB / RB (7 / 8) | Previous / next track during a race |
| View / Menu (18 / 20) | Insert coin / Start or pause |
| D-pad | Navigate menus |

Free Play does not require credits. L3 and R3 were not identified on this rim. Hold either shoulder button for a single track change. Existing profiles keep their saved assignments. Use **W > M > Enter** to replace the button layout with the preset. **B** edits the nine wheel actions individually. An explicit assignment takes priority over an automatic X binding.

The KD3 uses automatic DirectInput output in the game and **3 · DirectInput X** in FFB Lab. This overrides earlier SDL selections for the KD3. It leaves the driver's centring setting alone. The driver reports two actuators. We verify both and send a single finite effect to steering X only. A failed check blocks output. There is no SDL fallback.

A standalone bench test on one KD3 distinguished corner load, kerb vibration and a barrier hit with a 10% command ceiling. One driver also confirmed force feedback during a race on this model. Support remains experimental. Start with low driver strength and keep K: DRIVE STOP accessible. F8 cuts game output for the session. Percentages describe commands, not measured torque.

### Your wheel remembers your preferred Race strength

The game remembers your last racing limit for each wheel and launcher slot (1, 2 or 3). Newly enabled profiles start at 5%. On the next start or after reconnecting the wheel, the game asks before restoring a preference above 30%. The default keeps the lower limit. Wait at least a second, highlight **Accept risk and restore strength** and confirm with Enter or A only when ready. Esc or B declines. You can ask again by pressing Enter or A on **Race strength**. Lower settings, including a race mute, take effect without raising force. A normal pause keeps the confirmed limit.

**MOZA R12** owners can try **Pause > Force feedback > Spike / MOZA R12 > Apply settings**. Thanks to Spike788 for sharing his setup. It loads Enhanced, 180 degrees, Sport centring, 100% steering, 70% vibration, 200% boost, Strong tyre feel, Linear DD, Strong damping and Medium soft lock. The three mix controls are at 100%. Match the rotation in Pit House. The 70% preset uses the same once-per-session confirmation above 30%. You can keep it low. The preset uses the regular game-wide mix settings. Pedal calibration, buttons and driver settings are unchanged. Only the preferred race limit is specific to the wheel and slot.

**Handling** builds tyre load in shallow bends and keeps the countersteering cue as the spring unloads in a long slide. Car selection uses cabinet feedback when available or a steady spring. Thanks to @antonioneves69 for [PR #19](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/pull/19). Enhanced adds directional car and wall contact. Sustained scraping counts as one hit. Enhanced eases peaks near full lock.

### One installation, one corner test

1. Download **SDX-Portable-win64-0.8.0-rc9.zip**. Skip the other files for driving. Keep a backup before upgrading.
2. **Fresh install (simplest)** — extract to a new folder. Open **SDX-RC9 → Setup.cmd**, select your own extracted SDX 1.003 files and choose **Build & install**. **Upgrading instead?** Close the game and back up your wheel installation. Copy the contents of SDX-RC9 beside your existing Start.exe. Keep Local. Run Setup.cmd, leave the game folder blank and choose Upgrade. Choose only one installation route.
3. Secure the wheel, use low driver torque and keep the hardware stop within reach. Run **Start.exe**, press **W** and check steering and both pedals with game forces off. Follow calibration with Enter. On the preview screen use **F** to enable game FFB at **5%**, then **Enter** to save. On Fanatec CSL DD check the steering bar, switch with **Tab** if needed, and save once even with an existing profile.
4. Start Single Player. Open **Pause → Force feedback** and choose **Enhanced**. Leave the mix at 100% and choose **Apply settings**.
5. Drive a familiar bend, then try **Tyre feel → Medium** at the same speed. Stop if the wheel pulls the wrong way.
6. **Optional comparison** — only with comfortable, predictable steering, keep the same mix and repeat that bend at the same speed with **Race strength** one step higher. Right adds five points. At the first warning above 30%, read it, wait a second and choose the second option with Enter or A only if ready. Left lowers the limit. Report both percentages, corner weight, return to centre and any lost detail. Stop for unexpected pull or oscillation. **F8 cuts game forces.** A high number is never a goal.

**From the previous test** — Thanks to @antonioneves69 for [PR #18](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/pull/18). Tyre feel can now load on ordinary road, the sand cue releases on return to asphalt, and the CSL DD wheel and peripheral entries can be distinguished. Pad rumble also uses the wall contact flag. Corner resistance above 100% engages earlier on shallow bends. Original uses arcade forces and bypasses Tyre feel.

### Force feedback

**W** opens calibration in the launcher. **F** toggles game forces on or off. Press **Enter** to save. Keep base torque low and the hardware stop within reach. Use **F8** to cut game forces for this session.

* **Race strength** sets the session ceiling in 5-point steps. Zero mutes racing forces. The startup setting still applies outside races. Confirm once above 30% per session on the same wheel and profile. The local preference files are stored as `Local/Wheel-<GUID>.race1` through .race3 and excluded from shared profiles.
* **Centring**, **Corner resistance** and **Road effects** adjust the mix from 0 to 200% in 10-point steps. At 100% each uses the original mix. The steering spring blends from centring to corner load with steering angle and speed. Road effects scale surface cues separately from collision strength. With Original selected, the board's road pages supply the cues. Apply saves the mix. Reset mix restores all three to 100%.
* **Tyre feel** is available in Enhanced only. Try Light or Medium first. Switching to Original preserves your tyre setting. Restart when prompted to initialise the arcade board.
* Choose **Apply settings** to save the mode and mix. **Esc** discards pending edits. Race strength saves independently. For a diagnostic pulse use **FFB Lab** with the game closed.
* Detection favours a saved, verified wheel over USB order. A product name alone can suggest input calibration but cannot authorise forces. If a device is missing, press W, cycle devices with Tab and check wheel-check.txt.

### Music, engine and water settings

* **Pause → Audio mixer → Sound balance** offers **Arcade** (90% music and 135% engine) and **Classic** (100% each). Choose **Apply settings** to save. Arcade is the starting point for new profiles. Existing mixes keep their saved values. The preset changes only music and engine levels.
* **Engine volume** runs from 0 to 200% in 5% steps. At 100% the engine keeps its original gain. Adjusting either fader independently can show **Custom**. Both seats share the mix in Split Screen.
* **Collision sounds.** Rebounds, car impacts and layered barrier hits now have separate gains. The Effects slider controls all three. Engine, music, voices, tyre squeal and continuous scraping retain their previous levels.
* **Music continuity.** The player now reports the beginning of the ring buffer when a block ends on the wrap point. This prevents a repeated refill roughly every 54.6 seconds with 44.1 kHz songs and 1,024-frame output. A 5 Hz filter removes the steady bias in the original music stream.
* **Enhanced water** keeps the reflection direction and varies ripple brightness. RC8 also cools green reflections in this shader. Colour grading remains a separate setting.

### Engine sound and split-screen forks

* **Player engine.** The mixer now fades changes in the engine layers over 128 samples (about 2.7 ms at 48 kHz). A small cut near 540 Hz and lift around 3.1 kHz target the muffled buzz. This filter applies only to the engine bus. The pitch, loop points, music and voice levels are preserved. To isolate a sound, compare **Pause > Audio mixer > Player engine** at your normal setting and at zero, applying each change. Restore your usual volume afterwards.
* **Original Course.** Linked players now have a separate allowance for decoding the next road and branch when the frame deadline has passed. The game still decides when the road and collision data are ready. If the track disappears, note which view, course and fork, then save the relevant [route], [course] and [vs] lines from **Local/versus-p1.log** and **Local/versus-p2.log** before the next race. Remove personal paths.
* **For builders.** Run `python src/check_audio_course.py` with SDX_GCC set to your MinGW-w64 compiler for the stereo, response, ramp and two-seat deadline tests.

### Optional higher force limits

**Safety.** Strong forces can cause injury. Secure the base and wheel, start with low driver torque and keep the hardware stop within reach. F8 cuts the game's commands only. Stop immediately for unexpected motion, lost output or driver errors. Percentages refer to requested output. Physical torque varies by device.

**Compare two limits.** Under **Force feedback**, highlight **Race strength**. Right adds five percentage points. The first time you exceed 30%, read the warning, wait at least a second, choose **I accept the risk. Raise limit** and press Enter or A. Left reduces strength immediately. A supported wheel can request up to 100% of the command range. Full output can be violent. Use the lowest comfortable setting. Restarting or reopening the wheel requires confirmation to restore a limit above 30%. A disabled launcher profile stays disabled. Simucube Link keeps its 5% restriction.

**Feedback wanted.** Keep the driver, rotation, method, boost and car unchanged. Compare steering weight in the same bend, centring on exit and vibration at the verge. Report both limits, the wheel model, method and what changed after a pause. The limit scales the whole force mix, including lighter effects. It cannot restore a missing effect or a failed device connection. Share only relevant wheel lines with private paths removed.

**Standalone lab, advanced settings (F2).** L requests a higher command limit after steering verification. Above 5%, release Space and confirm each step with F10 after reading the warning. K lowers or cancels. Maximum 30% on eligible devices. See [FFB-LAB.txt](FFB-LAB.txt).

### Sveakungen Arcade

Choose **Racing → OutRun 2 → Start** to open the game menu, even while holding Shift. For setup, choose **Game Settings → Open game settings**. If the local installation needs attention, Start explains how to open settings. Outside the arcade, holding Shift while opening **Start.exe** still opens setup.

**New installation** · See [First drive](#first-drive) below. After installation, select **SDX-RC9/Start.exe** in Sveakungen Arcade if it hasn’t been detected.

## Standalone FFB Lab

**Testing a wheel without installing the game?** Extract **SDX-FFB-Lab-win64-0.8.0-rc9.zip** and run **FFB-Lab.exe**. The same tool is included in the portable game kit. See [FFB-LAB.txt](FFB-LAB.txt) for the controls. Start with low driver strength. F2 then B selects the lower custom pulse. Close the game first.

### First checks

- **Scan-Inputs.cmd** starts the lab in input-only mode. Tab selects a device, including an unknown USB controller. Move one control at a time, then press S for an input report. This mode does not start the haptic subsystem or send forces. No automatic uploads.
- **Turtle Beach KD3** uses the [native USB ID 10f5:7130](https://lkml.iu.edu/2612.1/09266.html). A matching product name alone allows calibration only. Check the ID in Windows before any motor test. Follow [Turtle Beach setup](https://support.turtlebeach.com/s/article/velocityone-race-kd3-setup-firmware-update?co=en_US&language=en_US) and keep K: DRIVE STOP accessible.
- **MOZA R3** starts on Enhanced if no method has been saved. Keep the same low limit for comparison. Check centring in a gentle bend separately from road vibration. For a DirectInput check, close the game and run FFB Lab. The R3 defaults to method 3. A second actuator is accepted only with the verified X/Y layout and single-axis readback. Save the report with S. Increasing the limit cannot resolve a failed device check.
- **Simucube 3 via Link** is experimental. Use W then Tab to select the steering device. A Link hub (16d0:0d66) can carry accessories. Its ID alone cannot enable forces. Output requires an unambiguous haptic device, calibrated X steering and one verified DirectInput X actuator. Use [Safe mode](https://docs.simucube.com/Simucube3/Software/Setup.html) and low torque. The lab uses method 3 with a 2% spring and separate single pulses. In-game output is off or capped at 5%. If unavailable, save the force report with S and stop there.
- **Separate button box**. After calibrating, X cycles USB devices and Off, clearing the box bindings in the draft. V binds the selected box. B still binds the wheel. Both can run the same nine actions. Use arrows to choose an action, Enter to clear it and Esc to finish binding. Press Enter in the preview to save. The box is local to the profile and excluded from shared files. It does not occupy a second player slot. Profiles with a box use format 7. Keep a separate copy for older builds.

These changes were tested with simulated devices. Physical feedback still needs confirmation. Keep hardware stops within reach. F8 stops game commands only.

### G923 and RS50 pause and resume test

This build addresses [alternating steering resistance after pause](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/5#issuecomment-8199884845). Use the portable game kit for this test. The standalone lab cannot exercise race transitions.

Keep driver strength low. With the wheel calibrated, use Enhanced, the same driver rotation and the 5% game limit. On the same stretch of road, pause and resume four times without changing settings. Check for consistent centring and road feel after each resume. Stop for unexpected motion and use F8 to cut game forces. Share only the wheel lines and what you felt.

### How it works

1. **Race start** stops previous commands but retains the verified connection when the same wheel and method are in use. The first valid frame ramps up from zero. A cutoff stays latched.
2. **Compare force methods** on the same wheel without game files. Select **2** for SDL Cartesian X, **1** for SDL steering or **3** for native DirectInput. Use the same pulse or spring, rim position and limit. Press **Y** or **N** after each test and **S** to save your report.
3. **Menu recovery** keeps the wheel open during pause. Check for **binding retained** and the **first 1500 ms** status line. If a new SDL connection is needed and the first attempt fails, one input poll and a single retry are allowed on the same verified device. F8 and failed stops block output. The driver can report playback even if you feel nothing.
4. **FFB Lab** is a standalone x64 executable with static SDL2. It requires a recognised USB ID, distinct device and verified X movement. The game still uses the normal launcher calibration. The lab starts with an input check and never runs a force test automatically.
5. **Wheel direction** uses an explicit X vector on recognised Thrustmaster T300, T248, T150 and TMX USB modes and MOZA R3 (346e:0005) with a single force axis. The R12 profile is unchanged. For comparison see [Driveclub notes on the MOZA R3](https://github.com/OverkillLabs3/driveclub-recomp/blob/main/src/runtime_logiwheel.inc). The game logs any fallback to the steering selector. The lab keeps both methods separate.
6. **Countdown audio** lowers the crowd by about 18 dB and holds both road channels at zero on the stationary grid. They fade back in as the car rolls. Later stops retain normal levels. Please report any remaining noise at the number 2, especially with the accelerator released.

**T300RS testers** can reuse an existing exported `Wheel-share.txt` with the same pedal source. Copy it to the new `Local` folder, press **W** then **I**, check the meters and save with **Enter**. Keep the driver at 270 degrees if that is your usual setting. At 90 degrees from centre, about 67% is expected.

Physical feedback remains experimental. Virtual devices cannot establish the torque or direction felt on real hardware. Use FFB Lab for hardware comparisons. The lab tests steering X independently of saved game calibration.

## MOZA R3 input test

Wheel Test 13 recognises the combined R3 layout reported in [#15](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/15#issuecomment-8195910994) even when the product name triggers the accessory filter. Check for **resolved model 3** and **MOZA R3** in the scan report. The fallback requires USB 346e:0005, 8 axes, 128 buttons, 1 hat and a matching device signature or combined wheel and pedal name. Duplicate bases block output. Physical R3 feedback is unconfirmed.

The second binding, **Enter / A (View in race)**, confirms menu selections. Unassigned POV 1 up/down now navigate the launcher, pause and arcade menus even when paddles are mapped to both shifts. Explicit POV bindings take priority. Your existing bindings are kept.

1. Press **W** in the launcher. Check the selected wheel, calibrate steering and both pedals, then leave game FFB off while testing buttons.
2. On the input preview, press each control separately. Check the last input shown under the meters. **Button 127** means SDL index 126. A directional switch may show as **POV 1 Up**. Return it to centre between directions.
3. Press **B**. Use **Up / Down** on the keyboard to pick one of the nine actions. Press the wheel control, then **Esc** to finish binding and **Enter** to save. Reopen the setup to check the assignment. A mapped POV direction replaces its default shortcut. Older builds cannot read profiles containing POV assignments.
4. If the launcher shows **FFB unavailable**, check the USB ID and duplicate device status in `Local/Wheel-check.txt`. A successful ID check only means the device is eligible. If eligible, **F** selects 5% from Off. Save with **Enter**. Keep the driver at low strength. **F8** stops game forces for this session.
5. Please report the build, button count, the last input shown for any missing control, and whether the FFB limit stays set after reopening. Share only the scan report and relevant `[wheel]` log lines without personal information.

## Tyre feel

This experimental build includes the RC5 Fix 3 input monitor, calibration and offline setup. It adds a way to feel corner entry and the transition to a slide through the steering spring. It estimates grip from steering, speed and the car's slide angle. The arcade game does not supply individual tyre loads here.

1. Extract **SDX-Portable-win64-0.8.0-rc9.zip** to a new folder. Keep your previous build for comparison. Run **Start.exe** with your own SDX 1.003 files. Press **W** in the launcher to set up the wheel.
2. Under **Pause → Force feedback** choose **Enhanced**, adjust **Tyre feel**, then choose **Apply settings**.
3. Drive the same bend with **Off** and **Medium** at similar speed. Keep the car, force limit, boost, centring strength and method the same. Compare how the wheel loads up when turning in, how the resistance changes as the car slides and how it settles when you straighten out.

**Light**, **Medium**, **Strong** and **Max** progressively change steering resistance. The selected race limit applies. Test this during a race.

For feedback, include the wheel model, method, force limit, boost, centring and the two Tyre feel settings you compared. The periodic `[wheel]` tyre feel lines in **Local/runtime.log** show requested spring changes before limits. They cannot measure the torque at the rim. Please omit personal paths and serial numbers.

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

New KD3, T300RS, G29, G920, G923 and RS50 setups offer suggested button layouts for supported IDs. For other wheels, setup uses available SDL Xbox button and hat bindings. A model preset takes priority, so a paddle already assigned to shifting cannot also change music. Buttons without a known mapping need manual assignment. On the calibrated wheel screen press **M** to load the preset or **B** for manual binding. Verify buttons with your rim and driver, then press **Enter** to save. Existing bindings remain in place until edited.
Direct Drive requires a recognised USB ID, unambiguous device selection, calibrated X steering, one X actuator, foreground exclusive access and a finite constant effect. The app checks steering against SDL. If the driver cannot meet the requirements, check **Local/runtime.log**. KD3 and Simucube Link use Direct Drive only. Other supported models can compare Enhanced and Classic. KD3, R3 (346e:0005) and Link (16d0:0d66) can use a verified X/Y layout. Other models require a single steering actuator. A fault that cuts output requires a restart. No vendor-specific TrueForce or SDK effects are used.

### MOZA R12 and Logitech RS50

Wheel Test 09 retains the Logitech RS50 profile and a third R12 USB ID. Select native PC mode on your wheel before opening the launcher. In **W**, select the base with **Tab**. Use **J** for separate pedals and **K** for a separate shifter. These can be from other manufacturers. Only the calibrated wheel receives game forces. The launcher scan report in `Local/Wheel-check.txt` identifies the profile and USB eligibility.

| Base | Output identification |
| --- | --- |
| MOZA R12 | 346e:0006, 346e:0016, 346e:001c |
| Logitech RS50 | 046d:c276 in native mode. Shared 046d:c272 is accepted only with an RS50 product name. |

The RS50 start-up and console IDs, name-only R12 matches and duplicate devices with an indistinguishable SDL GUID stay input-only. Reconnect in native PC mode, rescan, and check the IDs. The [LibreCorsa hardware table](https://docs.librecorsa.org/porting/wheel-hardware/) and [RS50 protocol notes](https://github.com/mescon/logitech-trueforce-linux-driver/blob/master/docs/PROTOCOL_SPECIFICATION.md) describe the USB variants. Both bases have been simulated. Hardware testing of this revision is pending.

### MOZA R12 and CRP2

This is an experimental profile. Virtual SDL tests cover steering, pedal calibration, saved profiles and reconnects. Physical steering, brake feel and force feedback still need a hardware test.

1. Check both pedals in [MOZA Pit House](https://support.mozaracing.com/en/support/solutions/articles/70000668979-moza-crp2-pedals-support). Use one connection for the pedals. Connect them directly to the PC by USB, or use the base if Windows exposes independent throttle and brake axes there.
2. Open **Start.exe** and press **W**. Check that the selected wheel is **MOZA R12**. A new profile automatically selects a single recognised USB pedal set. Some devices report **MOZA CRP family**. Use **J** to change the source. If two devices share an identical ID, disconnect the extra set before calibrating.
3. Release both pedals, centre the wheel and follow the steering prompts. Press the throttle fully when prompted, then release it before capturing the brake. Use the pressure you normally want for full braking. Check each live meter independently and press **Enter** to save. Slots **1**, **2** and **3** let you keep separate calibrations.
4. Start with force feedback **Off**. If the R12 is recognised only by name, forces stay disabled. After a USB reconnect, release the pedals before using them again.

If the setup fails, include the device names and USB IDs from the wheel check and the relevant `[wheel]` lines. Developers with MinGW-w64 and SDL2 can run `python src/check_moza.py` with the physical RS50, R12 and CRP disconnected.

Report your wheel, driver version, steering range, selected method, limit, spring direction and whether the two tests and road edge were perceptible. Copy only the `[wheel]` lines from `Local/runtime.log` before the next launch. Check that the first line identifies Wheel Test 21 and 0.8.0-rc9. Keep private paths, full logs, game files and `Local` off GitHub.

Hardware comparisons are pending. With MinGW-w64 and SDL2 headers on Windows, run `python src/check_wheel.py` for the mock SDL and DirectInput tests. They exercise limits, direction, driver faults, focus loss and expiry without game files or a physical wheel.

## V-Sync

V-Sync is on by default. To change it while playing, choose **Pause → Graphics → V-Sync → Apply settings**. In Split Screen, choose **Pause → Frame rate & benchmark → V-Sync → Apply settings**. One setting controls both views. The choice is saved in `Local/OutRun.ini` as `vsync=1` (on) or `vsync=0` (off). No restart is required.

For a 60 Hz display, start with **Frame rate 60 Hz** and **V-Sync On**. The frame limit sets the target speed. V-Sync asks OpenGL or DXGI to present at the display refresh. If tearing persists, check the refresh rate in Windows and let the application control sync in the graphics driver profile for `Local/win64/or2.exe`. The start menu and launcher use separate executables. To see 120 Hz 3D output, select a display mode of at least 120 Hz.

This build includes the graphics and wheel changes below. The optional NVIDIA bridge remains a local add-on. Use a fresh folder and keep your previous installation until you have tested your display.

## Optional DLAA

Choose **Single Player → Pause → Graphics → Anti-aliasing → NVIDIA DLAA → Apply settings**. Use **3840 × 2160** for native 4K. The first activation can take several seconds. The race runs at the selected resolution with no upscaling. The HUD, CRT filter and any 120 Hz presentation step come later. Select **SMAA Ultra** to return to spatial AA.

The optional bridge is loaded from **Local/DLAA/sdx_ngx.dll**. Placing a DLSS DLL next to Start.exe does not enable DLAA. This experimental path needs an RTX GPU, the NVIDIA OpenGL driver with WGL/D3D11 sharing and the optional local NGX bridge. Split screen and an unavailable bridge use SMAA Ultra. The regular game build needs no NVIDIA SDK. The bridge and NVIDIA files are excluded from the source and portable kits.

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
| Turtle Beach | VelocityOne Race KD3 (10f5:7130, experimental) |
| Universal | Tab cycles devices, including unrecognised wheels. Steering, buttons and pedals only. |

Use one wheel at a time. Presets start with forces off. These are starting values for tuning, not manufacturer calibrations. Driver mode and firmware can change the name and ID. Check input in joy.cpl first. For a KD3 use the [PC setup instructions](https://support.turtlebeach.com/s/article/velocityone-race-kd3-setup-firmware-update?co=en_US&language=en_US). If your device is missing, press **W**, then **Tab** to pick it manually. Tab discards unsaved edits when changing devices. Avoid selecting an ordinary gamepad as a wheel.

| In Wheel setup | Action |
| --- | --- |
| J | Cycle pedal devices before calibration. Changing source restarts calibration. Stop at the wheel base for built-in pedals. For a separate USB unit, select its name and use both pedals on that unit. |
| B | From the preview bind Start / pause, Select / View, Back, extra pause, upshift, downshift, coin and both track controls. Enter skips and clears an action. Esc ends binding. Enter again saves. |
| K, then S | At the preview choose a USB shifter, then teach two distinct buttons for sequential shifts. |
| K, then H | Teach six distinct H-pattern positions. Esc cancels setup. Delete clears the shifter at the preview. |
| T | At the preview use arrows to adjust range, steering and pedal dead zones. Enter or Esc returns to the preview. 50% range reaches full in-game lock halfway through the calibrated travel. Mechanical stops and driver rotation remain unchanged. |
| E | Export this preview to Local\Wheel-share.txt, replacing any previous export. This contains calibration, button numbers, seat and tuning. No device GUIDs, personal paths, game files or enabled forces are shared. |
| I | Import Local\Wheel-share.txt into the selected draft on a matching model and pedal connection type. Select your USB devices locally. Review the meters and bindings. Enter at the preview saves, Esc cancels. Different rims or drivers may require recalibration. |

To share a setup on GitHub, post only the contents of Wheel-share.txt with your model, wheel mode and pedal connection. Never post the Local folder. The game reads the previous test formats as well. Keep a backup before saving because older tests cannot read the new format.

**Audio and graphics** — The mixer now follows signed pitch changes in engine layers and interpolates fractional sample positions. On the music screen hold Brake and shift up or down for sound balance. Default Xbox controls are LT and D-pad up/down. Keyboard defaults are Down Arrow and Z/X. The pause menu also has an Audio mixer. On AMD hardware the standard pause panel tries a direct framebuffer copy for single-sample output. Check for the [pause] panel blit line in the runtime log. Feedback on physical AMD systems is welcome in [#1](https://github.com/davidptrssvea/OutRun-2-SP-SDX-Recomp/issues/1).

### Logitech force feedback test

When game forces are enabled, the G920 and G923 now try an explicit X direction on devices reporting exactly one force axis. Multi-axis devices keep the steering selector. The game waits until both required effects and the worker are available before requesting that driver centring be turned off. It checks for effects that go idle during playback. Forces still start disabled on new profiles. The saved startup limit remains capped at 20%.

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

Wheel forces default to **off**. In the calibration preview press F to enable forces at 5% or switch them off. This is a limit on game requests, not a physical torque measurement. F8 cuts the game's effects for this game process. Start with steering only. Recalibrate with R if the axes look wrong. Hardware testing is pending. Press Enter to rescan if the wheel is missing. Each Wheel setup scan writes a short local report to `Local\Wheel-check.txt`. It records the SDL version, device count, vendor and product IDs, model matches, gamepad detection and selected input counts. It contains no serial numbers or device paths. No report is uploaded automatically.

This test is based on antonioneves69's PRs #2 and #3 at 88adf65. The new calibration, seat handling and output safeguards are local changes. Preserve all license notices. Keep the configured Local directory private.

## 0.8.0-rc4

* Select **TAA Light**, **TAA Balanced** or **TAA Strong** under **Anti-aliasing** in the pause menu. This release also adjusts bright coastal surfaces and the way distant shadows appear.
* Press **Start** on the controller during a race to pause. Settings use smaller type and consistent styling for long profile names.
* The 120 Hz presentation path now prepares shaders during loading and reduces work at the starting line. Horizontal and vertical Split Screen share CRT processing for each pair of frames on supported hardware. The 4K shadow filter retains its sample pattern.
* For 4K Split Screen, choose **2160p** and **120 Hz** on a suitable display. The two views share one 3840 x 2160 output. Interpolation adds a display frame between simulation steps. Performance depends on your hardware, driver and display mode.

## First drive

1. Extract the **Portable-win64** ZIP to a writable local folder such as `D:\Arcade\SDX`. Long local paths, spaces and Unicode folder names work. Keep Start.exe, SetupHost.exe and SetupHost.exe.config together. If Windows refuses to start the EXE from a deep folder, copy just Start.exe to your desktop, open the copy and select your installed SDX folder. Keep the installation outside your game dump.
2. Run **Start.exe**. Select your extracted `or2g`, `disk0` or `Jennifer` folder. Choose **Verify**. The expected file is `disk0\Jennifer\Jennifer_VGA`, SHA-256 `08f8c25f1cfa76f5b413d57eff5a2cb38e875f459ef2d99a6d3ed9a1628f3725`. Disc images, archives and other revisions are unsupported. If only line endings differ in a shader (.fp, .vp or .txt), **Verify** previews the repair. **Build & install** restores the original line endings in a private copy and checks its exact size and SHA-256. The selected dump stays untouched. For other differences, restore the named file from the same revision. Verifying an installed copy with the folder field blank requires an exact match.
3. Pick your display, graphics profile, internal resolution and 60 or 120 Hz. Move a stick, press a trigger or use the arrow keys to check input. The guide tests up to two XInput controllers. The game uses SDL2.
4. Choose **Build & install**. Allow several minutes. The kit downloads about 117 MB of pinned MSYS2 packages, verifies every archive and compiles locally. No admin rights or preinstalled compiler, CMake, Git or Python needed. Your dump stays on your computer. Temporary tools and generated files are removed after the build.
5. Choose **Run benchmark** for an automatic Single Player drive, or **Save & play**. Future launches of **Start.exe** open Single Player and Split Screen from the same menu. Hold Shift when opening **Start.exe** directly to reopen setup. You can also use **Setup.cmd**.

## Requirements

Use a recent x64 Windows 11 installation with .NET Framework 4.8, the system curl and tar with Zstandard support, a current graphics driver with an OpenGL 4.5 or newer compatibility profile and ARB fragment program support, and at least 3.2 GB free for setup. Internet access is needed for the initial build and rebuilds unless a verified package cache is supplied. The release is unsigned. Verify the archive checksum before running. Keep Windows security protections enabled.

## Graphics compatibility

The setup guide checks the driver after installing from the guide, before opening the game menu and before a benchmark. It also checks the actual rendering context at startup. Hold Shift while opening Start.exe to reopen setup after a failed check. Install the latest manufacturer driver if Windows is using Microsoft Basic Display Adapter.

The renderer chooses capabilities automatically. Drivers with complete NVIDIA vertex program support retain the original path. On other drivers, including compatible AMD and Intel drivers, the runtime translates the local vertex programs in memory to ARB vertex programs, adapts fragment program syntax and uses core OpenGL occlusion queries. This requires ARB vertex programs and at least 215 environment parameter slots. No shader files from the game are included. A driver version alone cannot establish compatibility.

The alternate path has been exercised on Mesa llvmpipe and on NVIDIA hardware. Physical AMD and Intel cards still need testing. For a graphics report include the GPU, driver version and the lines beginning with `[graphics]` from Local/setup.log. Remove private paths before sharing.

## Steering wheels

See [Force feedback](#force-feedback) for the two driving modes. Close the game before running [FFB Lab](#standalone-ffb-lab).
* Wheel setup creates a local SDL mapping after calibration. Start with the wheel centred and both pedals released. Capture each position with Enter and confirm the preview before saving. For the first test use Single Player with other controllers disconnected.

Single Player and Split Screen have been exercised with virtual devices. Physical wheel testing is pending. Start with low strengths and keep your hands clear of the spokes.

## Your local copy

Game files and settings created during use stay under **Local**. The separate lab writes reports beside FFB-Lab.exe only when you press S. Move the entire extracted folder while the game is closed. Make one shortcut to Start.exe. Recreate that shortcut after moving if necessary.

* **Local/OutRun.ini** and **Local/display.txt** store your preferences. **Local/Backups** contains settings snapshots. Restore settings loads the previous snapshot and saves your current settings first.
* The launcher, driver profiles, records, ghost runs, photos and custom music all live under Local. Put your own music in **Local/Custom Radio**. The pause menu contains graphics, controls, sound, arcade settings, camera, photo and Time Attack options.
* The setup benchmark applies the selected settings, uses isolated test records and reports average presentation rate and p99 interval for a short driving sample. It cannot certify sustained performance over a full race. 120 Hz adds interpolated frames where supported. Simulation remains at 60 ticks per second.
* Keep this hardware test separate from the regular release. Retain the original installation and your backups.
* After a move or update, hold Shift while starting the kit. Leave the game folder field empty and choose **Verify**. The guide checks the local game files, required runtime files and settings. If it reports invalid settings, back up your INI and restore a known good snapshot before applying changes.
* Keep Local private. **Never upload a configured installation**. Use the source ZIP for a repository and attach the clean portable ZIP to a release. See [BUILD.md](BUILD.md) and [NOTICE.md](NOTICE.md).
