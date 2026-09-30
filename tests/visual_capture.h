#pragma once
class QApplication;
class QString;
namespace hdr {
class GalleryWindow;
class Catalog;
class DecodeService;
// Test-only driver for the real application entry point and temporary catalog.
void installVisualCapture(QApplication &app, GalleryWindow &window, Catalog &catalog,
                          DecodeService &decoder, const QString &temporaryDirectory);
}
