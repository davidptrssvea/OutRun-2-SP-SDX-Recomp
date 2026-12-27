# OutRun 2 SP SDX • Portable kit

An unofficial Windows x64 port for the SDX 1.003 revision. This kit ships no game executable, generated game code, graphics, audio, saves or other original game files. You supply an extracted copy of the supported game. The installer reads that copy, validates 2,063 files and creates a separate local installation.

## 0.8.0-rc4

* Select **TAA Light**, **TAA Balanced** or **TAA Strong** under **Anti-aliasing** in the pause menu. This release also adjusts bright coastal surfaces and the way distant shadows appear.
* Press **Start** on the controller during a race to pause. Settings use smaller type and consistent styling for long profile names.
* The 120 Hz presentation path now prepares shaders during loading and reduces work at the starting line. Horizontal and vertical Split Screen share CRT processing for each pair of frames on supported hardware. The 4K shadow filter retains its sample pattern.
* For 4K Split Screen, choose **2160p** and **120 Hz** on a suitable display. The two views share one 3840 x 2160 output. Interpolation adds a display frame between simulation steps. Performance depends on your hardware, driver and display mode.

**Updating RC3**

Close the game and back up your installation. Extract the new kit over the old one, keeping the existing `Local` folder. Run `Setup.cmd`, leave the dump field empty and choose **Upgrade** to rebuild the runtime. Replacing the guide alone does not update the game. Your selected graphics profile may need a custom AA setting to enable TAA Strong.

## First drive

1. Extract the **Portable-win64** ZIP to a writable local folder such as `D:\Arcade\SDX`. Use a short path (90 characters or fewer) with ASCII characters. Spaces work. Avoid percent and exclamation marks. Keep the installation outside your game dump.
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

## Steering wheels

A force feedback wheel gets forces worked out from the car: centring that grows with speed, counter-steer in a drift, kerbs and grass, engine shake, gear changes and impacts. Set them under **Drivers & feedback** in the pause menu. **Steering force** sets the centring, damping and counter-steer. **Vibration master** sets the road, engine, gear change and impact effects. **Drift**, **Road surface**, **Gear shift** and **Collision** adjust them one by one. Set **Steering force** and **Vibration master** to 0% to turn wheel forces off. Test it with **Test vibration**.

**Wheel feedback** on the same page selects the source of the forces:

* **Physics** is the description above, with a notch in the menus for each choice. This is the default.
* **Original** plays what the game sends to the wheel boards of its SDX cabinet: a spring and damper that follow the speed, and its own kerbs, knocks and hits. **Steering force**, **Vibration master**, **Road surface** and **Collision** scale it. **Drift** and **Gear shift** do not apply.
* **Combined** is Physics with the game's kerbs and knocks on top.

Original and Combined need a restart the first time, because the game starts its wheel boards while it boots. If that start-up fails, the game goes on with Physics. The lines beginning with `[board]` and `[wheel]` in Local/runtime.log say what happened.

* SDL2 must see the wheel as a game controller. If it does not, set the `SDL_GAMECONTROLLERCONFIG` environment variable to a mapping for your wheel before starting the kit. The steering must be mapped to a stick and the pedals to the triggers.
* Lower **Steering dead zone** under **Controller**. The default of 14% suits a stick, not a wheel.
* Set the rotation to about 270 degrees in the driver of your wheel, like the cabinet.
* The wheel must offer DirectInput constant force and spring effects. Other controllers keep normal vibration.

This is new and has not been tested on a physical wheel or in Split Screen yet. Start with low strengths and keep your hands clear of the spokes.

## Your local copy

Everything created during use stays under **Local**. Move the entire extracted folder while the game is closed. Make one shortcut to Start.exe. Recreate that shortcut after moving if necessary.

* **Local/OutRun.ini** and **Local/display.txt** store your preferences. **Local/Backups** contains settings snapshots. Restore settings loads the previous snapshot and saves your current settings first.
* The launcher, driver profiles, records, ghost runs, photos and custom music all live under Local. Put your own music in **Local/Custom Radio**. The pause menu contains graphics, controls, sound, arcade settings, camera, photo and Time Attack options.
* The setup benchmark applies the selected settings, uses isolated test records and reports average presentation rate and p99 interval for a short driving sample. It cannot certify sustained performance over a full race. 120 Hz adds interpolated frames where supported. Simulation remains at 60 ticks per second.
* For updates, close the game, back up Local and extract the new kit over the existing kit. Reopen setup and choose **Upgrade** or **Rebuild**. Leave the dump field empty to reuse verified local files, or select the original folder to repair modified files. Only listed game files are replaced during repair. User data is never part of a public build.
* After a move or update, hold Shift while starting the kit. Leave the game folder field empty and choose **Verify**. The guide checks the local game files, required runtime files and settings. If it reports invalid settings, back up your INI and restore a known good snapshot before applying changes.
* Keep Local private. **Never upload a configured installation**. Use the source ZIP for a repository and attach the clean portable ZIP to a release. See [BUILD.md](BUILD.md) and [NOTICE.md](NOTICE.md).
