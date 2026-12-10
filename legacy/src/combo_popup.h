#pragma once
class QComboBox;
namespace hdr {
// Call after obtaining/configuring combo->view(), before its first popup.
// Keeps Qt's popup, model, delegate and input handling; only removes the outer
// rectangular frame and clips its native window to the view's rounded surface.
void setupComboPopup(QComboBox *combo);
}
