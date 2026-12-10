#pragma once
#include <QColor>
#include <QIcon>
#include <QStringView>

namespace hdr::ui {
// Names refer to the bundled Lucide 0.468.0 subset in assets/icons.
// Vector-backed engine renders at the target display's actual scale.
// Invalid/default color follows the live theme; explicit colors stay fixed.
QIcon icon(QStringView name, QColor color = QColor(), int size = 20);
}
