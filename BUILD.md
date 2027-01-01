# Building and auditing

## Local use

On x64 Windows 11 extract the source archive, run **Build.cmd** to compile the Windows Forms guide and native entry point using the system .NET Framework compiler and MinGW-w64 x64 GCC, then run **Start.exe**. If gcc.exe is outside PATH, set the SDX_GCC environment variable to its full path before building. The prebuilt portable archive already includes both programs and needs no separately installed compiler.

### Long paths

Open **Start.exe** after extracting the entire kit. Keep SetupHost.exe and SetupHost.exe.config next to it. The native entry point starts the .NET guide and waits for it to finish. For long local paths or names that the game's legacy tools cannot represent, it opens a temporary directory junction on a local NTFS volume. The standalone menu uses the same mechanism. Windows removes the junction when its handle closes. Game files, settings and saves stay under the selected folder. There is no drive mapping or registry change.

The temporary folder needs to allow directory junctions. If the Windows shell refuses to start a deeply nested program, copy only Start.exe to a short folder and open it there. Select the SDX directory that contains SetupHost.exe. In the command line you can also run `Start.exe --folder "D:\Your long installation path\SDX" --doctor`. Use a ZIP extractor with long-path support. When choosing the original game folder, you can paste the full path into the setup window. Neither archive includes or2.exe.

The setup process uses the game file list in `game.lock` with relative names, sizes and SHA-256 values. It copies listed files to a private working folder, validates the copy, generates C from your ELF and applies the desktop changes in `src/adapt.json` only if each generated translation unit has the expected hash. Edits reference local spans by offsets. The generated files and build tools never belong in the repository. The native runtime, launcher, SDL2, OpenGL and audio dependencies reside in Local after installation.

### Automation

From the extracted folder, use the following commands with a command shell that waits for GUI applications. In PowerShell, pipe Start.exe to `Out-String` and check `$LASTEXITCODE`. A nonzero exit means failure.

```text
Start.exe --check "D:\My Dump\or2g"
Start.exe --install "D:\My Dump\or2g"
Start.exe --install "D:\My Dump\or2g" "D:\Verified MSYS2 packages"
Start.exe --doctor
Start.exe --graphics
Start.exe --configure 0 2 5 120
Start.exe --benchmark
Start.exe --upgrade
Start.exe --restore
Start.exe --setup
```

Use `--graphics` for the graphics check alone on an installed copy. A failed driver check returns a nonzero exit code and records the reason in Local/setup.log. The CLI installer can prepare a copy offline before a suitable GPU driver is available. Run `--doctor` before using that copy. The setup window runs the graphics check automatically after installation.

Some Windows builds of tar.exe require an external Zstandard filter. If tar reports it cannot launch zstd, setup downloads the [official x64 ZIP](https://github.com/meta/zstd/releases/download/v1.6.0/zstd-v1.6.0-win64.zip), verifies its SHA-256 and uses the extractor inside the temporary build folder. No system installation or PATH change is needed. For offline setup on those systems, place zstd-v1.6.0-win64.zip alongside the packages. Setup verifies the same hash and never downloads a missing offline file.

The optional offline folder must contain every archive listed in packages.lock under its exact filename. It is also accepted as the first argument after --upgrade. Package URLs are the filenames appended to https://repo.msys2.org/mingw/mingw64/. A missing or mismatched package stops setup. Do not ignore a checksum failure. Rebuilds generate a new local copy from the verified revision. The compiler runs with the portable tools and system folders on PATH.

Configuration arguments are the zero-based monitor, profile, resolution and target Hz. Profiles 0–3 are Arcade Original, Arcade Plus, Deluxe and Sunset Edition. Resolutions 0–5 are 720p, 900p, 1080p, 1440p, 1800p and 2160p. IDs 6–10 are 2560×1080, 3440×1440, 3840×1600, 3840×1080 and 5120×1440. Choose 60 or 120 Hz. Your Windows display mode and driver must support the requested presentation rate.

Run `--doctor` after installing or moving the kit. It checks the installed version, required files, all game file hashes, the native settings parser and the graphics driver. It does not start a race or benchmark the GPU. An unreadable profile blocks configuration. Keep a copy and use a known good settings backup.

## Public packaging

Use Python 3.10+, MinGW-w64 x64 GCC and the Windows .NET Framework compiler on the maintainer's machine. Run `python package.py` from the source folder. The script accepts only the files and hashes listed in release.lock. It checks paths, types, UTF-8 text, private paths and hashes. The packaging check rejects known nonempty dump files by SHA-256 even after renaming. It also checks for original relative paths. Review source changes separately for embedded data. The three binaries in the portable archive are freshly compiled in an empty temporary directory. Start.exe comes from entry.c and portable_path.h. SetupHost.exe comes from Kit.cs, Setup.cs and Updates.cs. Packaging runs src/check_updates.cs against the new portable ZIP in an isolated folder. To test shader verification separately, run `python src/check_verify.py path/to/SetupHost.exe` with the extracted executable. This uses synthetic inputs. FFB-Lab.exe is built from src/ffb_lab.c using the MinGW-w64 SDL2 development headers and static libSDL2.a. Run `python src/check_ffb_lab.py` with SDX_GCC set to the MinGW-w64 gcc.exe and its bin directory on PATH to exercise the mock devices. Run `python src/check_wheel.py` and `python src/check_moza.py` to check the game and launcher. All three ZIPs are reopened and every member is compared with the approved content.

After deliberate changes, review the complete diff, update the relevant SHA-256 entries in release.lock and review the allowlist. Do not derive a new list by walking a working installation. Keep Local, dist, photos, saves, original media, generated code and private paths outside version control. Recheck all three ZIPs before publishing. The SHA256SUMS file identifies the exact archives built in that run. Rebuilding the .NET launcher can change the archive hash.

## Troubleshooting

If startup fails, check `Local/setup.log` and `Local/runtime.log`. These can contain private paths. Review before sharing.

Close the game and back up Local before upgrading. During installation the guide keeps the previous files until it has written the new version marker. If a file operation fails, it attempts to restore the previous files. If recovery is blocked, the error message identifies the work folder to keep. Preserve that folder and your backup until you have verified the installation. Forced termination or power loss can interrupt recovery. Never delete Local to clear a build error.
