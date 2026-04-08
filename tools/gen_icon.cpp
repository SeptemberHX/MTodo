// Build-time helper: renders makeAppIcon() at several sizes and packs them
// into a multi-resolution Windows .ico file. The .ico is then referenced
// from mtodo.rc and linked into MTodo.exe so the process has a proper icon
// in Explorer / Task Manager / Alt-Tab.
//
// Usage: gen_icon <output.ico>

#include <QGuiApplication>
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QList>
#include <QtEndian>

#include "AppIcon.h"

static void writeU8(QFile &f, quint8 v)  { f.write(reinterpret_cast<const char *>(&v), 1); }
static void writeU16(QFile &f, quint16 v) {
    quint16 le = qToLittleEndian(v);
    f.write(reinterpret_cast<const char *>(&le), 2);
}
static void writeU32(QFile &f, quint32 v) {
    quint32 le = qToLittleEndian(v);
    f.write(reinterpret_cast<const char *>(&le), 4);
}

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    if (argc < 2) {
        fprintf(stderr, "Usage: gen_icon <output.ico>\n");
        return 1;
    }
    const QString outPath = QString::fromLocal8Bit(argv[1]);

    const QList<int> sizes = {16, 24, 32, 48, 64, 128, 256};
    QList<QByteArray> pngs;
    pngs.reserve(sizes.size());
    for (int sz : sizes) {
        QPixmap pm = makeAppIcon(sz).pixmap(sz, sz);
        QImage img = pm.toImage();
        QByteArray data;
        QBuffer buf(&data);
        buf.open(QIODevice::WriteOnly);
        if (!img.save(&buf, "PNG")) {
            fprintf(stderr, "Failed to encode PNG at size %d\n", sz);
            return 2;
        }
        pngs.append(data);
    }

    QFile f(outPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fprintf(stderr, "Cannot open output: %s\n", qPrintable(outPath));
        return 3;
    }

    // ICONDIR header.
    writeU16(f, 0);                         // reserved
    writeU16(f, 1);                         // 1 = icon
    writeU16(f, quint16(sizes.size()));     // image count

    // ICONDIRENTRY[] — 16 bytes each.
    quint32 offset = 6u + 16u * quint32(sizes.size());
    for (int i = 0; i < sizes.size(); ++i) {
        const int sz = sizes[i];
        writeU8(f, sz >= 256 ? 0 : quint8(sz)); // width (0 == 256)
        writeU8(f, sz >= 256 ? 0 : quint8(sz)); // height
        writeU8(f, 0);                          // colorCount (0 for truecolor)
        writeU8(f, 0);                          // reserved
        writeU16(f, 1);                         // planes
        writeU16(f, 32);                        // bitCount
        writeU32(f, quint32(pngs[i].size()));   // dataSize
        writeU32(f, offset);                    // dataOffset
        offset += quint32(pngs[i].size());
    }

    // Image data — PNG per entry (Vista+ supports PNG inside ICO).
    for (const auto &data : pngs) {
        f.write(data);
    }

    f.close();
    return 0;
}
