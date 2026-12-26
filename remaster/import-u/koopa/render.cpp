#include "model.h"
#include <QDir>
#include <QDebug>

int main(int argc, char *argv[]) {
    if (argc != 3) return 2;
    const QDir input(QString::fromLocal8Bit(argv[1]));
    const QDir output(QString::fromLocal8Bit(argv[2]));
    for (const auto &color : {QStringLiteral("green"), QStringLiteral("red")}) {
        for (int frame=0; frame<16; ++frame) {
            const QString name = color + '-' + QString::number(frame);
            QImage image;
            QString error;
            if (!renderModel(input.filePath("kuribo-" + name + ".obj"),
                             input.filePath("kuribo.png"), 256, 256, image, error)) {
                qCritical() << name << error;
                return 1;
            }
            if (!image.save(output.filePath("koopa-" + name + ".png"))) {
                qCritical() << "Could not save pose" << name;
                return 1;
            }
        }
    }
}
