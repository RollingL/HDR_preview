#pragma once

#include <QString>

class QGuiApplication;

namespace hdr {

// Writes small HDR and EXR files to a temporary folder and decodes them
// through the worker process. Returns 0 on success. Needs no display.
int runDecodeSelfTest();

// Renders known pixels in a real window and compares the screen result with
// the CPU reference, in flat and panorama mode. Returns 0 on success.
int runRenderSelfTest(QGuiApplication &app);

// Opens `path` in a real window, prints how long each loading stage took and
// optionally saves what is on screen to `screenshot`. Returns 0 on success.
// Exercises the library actions behind the sidebar and the settings on
// scratch data (see controller_test.cpp). Returns 0 on success.
int runControllerSelfTest(QGuiApplication &app);

// Drives the real window with mouse and keyboard on scratch data: toolbar
// layout at many widths, gestures on a thumbnail, where the keyboard focus
// goes when dialogs and pages change (see interface_test.cpp). Returns 0 on success.
int runInterfaceSelfTest(QGuiApplication &app);

int runLoadTest(QGuiApplication &app, const QString &path, const QString &screenshot);

} // namespace hdr
