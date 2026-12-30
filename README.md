CEED C++ (`CE`gui`ED`itor)
===========


CEED C++ is a GPL3-licensed, cross-platform, C++ port of the (now unmaintained) [python CEED](https://bitbucket.org/cegui/ceed/).
It provides a multi-tab CEGUI layout designer and imageset editor.

Collaborators are highly welcome.


Dependencies
-------------
1. [QtnProperty v2.0.3 (c7ff097+)](https://github.com/qtinuum/QtnProperty) - a Qt property framework. Sources are included, patched for Qt 6;
2. CEGUI [(master branch)](https://github.com/cegui/cegui) with the OpenGL3Renderer (OpenGL 3.2 or newer);
3. Qt 6.2 or newer (tested with 6.12). Qt 5 is no longer supported;
4. [zlib](https://github.com/madler/zlib) - update zip unpacking. Sources are included;
5. [minizip-ng](https://github.com/zlib-ng/minizip-ng) - update zip unpacking. Sources are included;

Preparing CEGUI
-------------
Windows: build CEGUI and either place it into /3rdParty/CEGUI/\[bin, lib, include, dependencies\] or fix your local .pro file to point to the build. If you have your cegui and ceed-cpp repo folders side by side, use /3rdParty/CEGUI/update_cegui_win_sdk.cmd. Prebuilt 32-bit CEGUI for Windows is included into the [GitHub release](https://github.com/cegui/ceed-cpp/releases).


Building with Qt Creator
-------------
Open the Editor.pro with Qt Creator


Building with MSVC 2019 or later (64-bit)
-------------
Use your favorite shell to go into the ceed-cpp directory, and run:

```
qmake -tp vc
```

You can then build it using the generated Visual Studio project files.


Building on Linux
-------------
Install the development packages of Qt 6 (qtbase), FreeType and glm. Build CEGUI and put its headers into /3rdParty/CEGUI/include (including the generated `CEGUI/Config.h`) and its libraries into /3rdParty/CEGUI/bin/release or /3rdParty/CEGUI/bin/debug. Then run in a separate build directory:

```
qmake6 <path to ceed-cpp>/ceed-cpp.pro CONFIG+=release
make -j$(nproc)
bin/ceed
```

The CEGUI libraries and data files are copied next to the executable, so it can be started from any directory.


Acknowledgements
----------------

- The python CEED Team and contributors for the original source code this is based off of.
- [OpenSSL](https://www.openssl.org/). Distributed under the [double license of the OpenSSL and SSLeay licenses](https://www.openssl.org/source/license-openssl-ssleay.txt). Copyright (c) 1998-2021 The OpenSSL Project. Copyright (C) 1995-1998 Eric Young.
