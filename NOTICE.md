# Notices

This is an unofficial desktop project. No affiliation with or endorsement by the original publisher or vehicle manufacturers is implied. Game names identify the compatible revision. No game assets, original executable, translated game binary, generated translation units or original game art are included. Users provide their own compatible files.

## Source inventory

* The runtime and lifting tools are modified from [lindberghrecomp](https://github.com/lialan/lindberghrecomp) and its pcrecomp component. The checked-out base revision of the runtime is 180d531e857cb83263895037669f66a0ccbcaba2. Preserve the [runtime MIT notice](src/lindberghrecomp/LICENSE) and [pcrecomp MIT notice](src/lindberghrecomp/pcrecomp/LICENSE), copyright 2026 sp00nz.
* Integration work is based on [lindbergh-recomp-ports](https://github.com/lialan/lindbergh-recomp-ports), base revision 13d758a0a95d4e1aba81c60df9e89a8b9c789deb. The upstream [MIT notice](THIRD-PARTY.txt) is included.
* Doug Lea's allocator carries its own permission notice in [malloc.c](src/lindberghrecomp/third_party/dlmalloc/malloc.c).
* SMAA shader code and lookup tables are from [iryoku/smaa](https://github.com/iryoku/smaa) and are independent of the game. Keep the [SMAA notice](src/lindberghrecomp/src/runtime/smaa/LICENSE.txt) with the source.
* The wheel force feedback in [or2_wheel.h](src/lindberghrecomp/src/runtime/or2_wheel.h) is adapted from Endprodukt's OutRun 2 SP SDX physics force feedback in [njz3/linuxloader](https://github.com/njz3/linuxloader), first added in commit a233e8a. Linux Loader is by the [Linux Loader Development Team](https://github.com/lindbergh-loader/) and licensed under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/). That file is under the same terms, which exclude commercial use. The header lists the changes.
* The model of the cabinet's wheel boards in [or2_board.h](src/lindberghrecomp/src/runtime/or2_board.h) is adapted from njz3's force feedback in the same project, under the same CC BY-NC-SA 4.0 terms. Its shortened start-up, used in [wheel_boards.py](src/lindberghrecomp/tools/recomp/wheel_boards.py), and the menu notches follow Endprodukt's work there.
* The portable guide draws its own interface. The setup executable is built from the two included C# files. It contains no executable resources from the game.

## External dependencies

The list in packages.lock pins packages used only during a local installation. Neither archive distributes MSYS2, Python, Capstone, GCC, MinGW, SDL2, OpenAL Soft, GLEW, zlib or their DLLs. The user obtains these from MSYS2 or their own verified package cache. Their respective licenses apply. Do not distribute Local or a configured game folder.

No new blanket license is granted here for project-specific changes. The project owner should choose terms for those changes before public distribution. Existing notices remain in effect.
