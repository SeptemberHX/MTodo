#ifndef MTODO_ICONFACTORY_H
#define MTODO_ICONFACTORY_H

#include <QColor>
#include <QIcon>

// Multi-resolution vector-ish icons rendered from QPainter primitives. Each
// factory returns a QIcon pre-populated with pixmaps at 1×, 2× and 3× the
// logical size so Qt picks a crisp one at any device pixel ratio.
namespace IconFactory {

// Two diagonal arrows converging on the centre — "shrink to pill".
QIcon shrinkIcon(int logicalSize = 14,
                 const QColor &color = QColor("#E6EDF5"));

// Calendar glyph (rounded rect body with two binding ticks + separator).
QIcon calendarIcon(int logicalSize = 14,
                   const QColor &color = QColor("#E6EDF5"));

// Three horizontal lines — "hamburger" menu.
QIcon menuIcon(int logicalSize = 14,
               const QColor &color = QColor("#E6EDF5"));

} // namespace IconFactory

#endif
