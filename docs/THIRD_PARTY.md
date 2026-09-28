# Third-party components

HDR Shelf links to unmodified Qt shared libraries and OpenImageIO. This document is an inventory, not a substitute for each dependency's license text.

| Component | Role | Upstream |
|---|---|---|
| Qt 6.11.2 Core/Gui/Widgets/Sql/Concurrent | UI, process management, SQLite plugin | https://code.qt.io/cgit/qt/qtbase.git/tree/?h=v6.11.2 |
| OpenImageIO | HDR / EXR reading | https://github.com/AcademySoftwareFoundation/OpenImageIO |
| OpenEXR / Imath | EXR codec / floating point math | https://github.com/AcademySoftwareFoundation/openexr |
| SQLite | Local catalog through Qt SQLite plugin | https://sqlite.org/ |
| vcpkg transitive dependencies | Codec support | Pinned manifest in vcpkg.json |

Windows packaging copies all installed vcpkg copyright files and Qt LGPL/GPL/exception texts into `licenses/`. Retain them when redistributing. The pinned manifest identifies the source versions; corresponding upstream source and build instructions must remain available to recipients according to applicable licenses. The executable dynamically links Qt so compatible replacement libraries can be used. Do not introduce GPL-only Qt modules into the internal distribution without an explicit licensing decision.

The Mac development environment is conda-forge based and includes extra codecs. It is not a release dependency set and must not be copied into the Windows distribution.
