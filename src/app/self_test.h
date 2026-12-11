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

int runLoadTest(QGuiApplication &app, const QString &path, const QString &screenshot);

} // namespace hdr
