CEED C++ (`CE`gui`ED`itor)
===========

CEED C++ is a GPL3-licensed, cross-platform, C++17 port of the (now unmaintained and unreachable) python CEED.
It provides a multi-tab CEGUI layout designer and imageset editor.

Collaborators are highly welcome.


Features
--------
- **Layout editor:** visual canvas with anchors, snap grid, undo/redo, live preview, split XML code preview, widget hierarchy search with visibility/lock toggles, and a searchable Create Widget panel with preview grid.
- **Property inspector:** quick position/size/alignment controls, property search, changed-only and favourites filters, and inline editing of compound CEGUI properties and multiline text.
- **Imageset editor:** visual region editing, offset editing, overlap cycling, and XML code view.
- **Workspace:** project resource browser with pinned items, Command Palette (`Ctrl+Shift+P`), customizable dock workspaces, and light/dark Fusion themes.


Dependencies
------------
1. A **C++17** compiler (MSVC 2019/2022 x64, GCC, or Clang);
2. [QtnProperty v2.0.3 (c7ff097+)](https://github.com/qtinuum/QtnProperty) - a Qt property framework. Sources are included, patched for Qt 6;
3. [CEGUI](https://github.com/cegui/cegui) (`master` branch) built with `OpenGL3Renderer` (OpenGL 3.2 or newer) and `CEGUICommonDialogs`, plus `glm` and `FreeType` headers;
4. Qt 6.2 or newer (tested with 6.12): `Core`, `Gui`, `Widgets`, `OpenGL`, `OpenGLWidgets`, `Xml`, `Network` (plus `Test` for unit tests). Qt 5 is no longer supported;
5. [zlib](https://github.com/madler/zlib) - update zip unpacking. Sources are included;
6. [minizip-ng](https://github.com/zlib-ng/minizip-ng) - update zip unpacking. Sources are included.


Preparing CEGUI
---------------
Build 64-bit CEGUI (`master` branch) with CMake.

- **Windows:** place the build into `/3rdParty/CEGUI/[bin, lib, include, dependencies]` or adjust `ceed-cpp.pro` to point to your CEGUI build. If your `cegui` and `ceed-cpp` folders sit side by side, you can use `3rdParty/CEGUI/update_cegui_win_sdk_x64.cmd`.
- **Linux:** put the CEGUI headers (including the generated `CEGUI/Config.h`) into `/3rdParty/CEGUI/include` and the shared libraries into `/3rdParty/CEGUI/bin/release` or `/3rdParty/CEGUI/bin/debug`.


Building with Qt Creator
------------------------
Open `ceed-cpp.pro` in Qt Creator.


Building with MSVC 2019 or later (64-bit)
-----------------------------------------
From a 64-bit Visual Studio developer shell, create a separate `build` directory and generate the project files:

```
mkdir build && cd build
qmake -tp vc ../ceed-cpp.pro "CONFIG+=debug_and_release"
msbuild ceed.vcxproj -p:Configuration=Release -p:Platform=x64 -m
```

You can also open the generated `ceed.vcxproj` in Visual Studio. The executables and deployed runtime files are written to `build/bin`.


Building on Linux
-----------------
Install the development packages for Qt 6 (`qtbase`), FreeType, and `glm`. Then build in a separate directory:

```
mkdir build && cd build
qmake6 ../ceed-cpp.pro CONFIG+=release
make -j$(nproc)
bin/ceed
```

The CEGUI libraries and data files are copied next to the executable, so CEED can be started from any directory.


Running Unit Tests
------------------
The Qt Test unit suite lives in `tests/unit/unit.pro` and runs headless without an OpenGL context:

```
mkdir build-unit && cd build-unit
qmake6 ../tests/unit/unit.pro
make -j$(nproc)
QT_QPA_PLATFORM=offscreen ./ceed_tests
```


Acknowledgements
----------------
- The python CEED Team and contributors for the original source code this is based off of.
