"""Build the optional local RTX extension from an x64 MSVC developer prompt."""
from pathlib import Path
import argparse, shutil, subprocess, tempfile

source = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("sdk", type=Path, help="NVIDIA DLSS SDK checkout")
parser.add_argument("--local", type=Path, default=source.parents[1] / "Local")
args = parser.parse_args()
sdk = args.sdk.resolve()
lib = sdk / "lib/Windows_x86_64"
runtime = lib / "rel/nvngx_dlss.dll"
local = args.local.resolve()
if not (local / "win64/or2.exe").is_file():
    parser.error("Install the portable kit first")
for path in [sdk / "include/nvsdk_ngx.h", sdk / "LICENSE.txt", lib / "x64/nvsdk_ngx_s.lib", runtime]:
    if not path.is_file():
        parser.error(f"Missing SDK file {path}")
if not shutil.which("cl.exe"):
    parser.error("Run from an x64 Visual Studio developer prompt")
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cl.exe", "/nologo", "/EHsc", "/std:c++17", "/O2", "/MT", "/LD",
                    "/I", sdk / "include", source / "bridge.cpp", lib / "x64/nvsdk_ngx_s.lib",
                    "d3d11.lib", "dxgi.lib", "opengl32.lib", "user32.lib", "advapi32.lib",
                    "shell32.lib", "ole32.lib", "/link", "/out:sdx_ngx.dll"], cwd=work, check=True)
    target = local / "DLAA"
    target.mkdir(exist_ok=True)
    for path in [sdk / "LICENSE.txt", runtime, Path(work) / "sdx_ngx.dll"]:
        shutil.copyfile(path, target / path.name)
    print("Installed in", target)
