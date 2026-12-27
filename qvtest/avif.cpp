// Run against the packaged plugin and the test images in libavif's source tree.
#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtGui/QImageReader>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if(argc != 3)
        return 1;
    // Do not let a plugin in the build machine's Qt installation mask a missing DLL.
    QCoreApplication::setLibraryPaths({app.arguments().at(1)});
    const QDir samples(app.arguments().at(2));
    const auto formats = QImageReader::supportedImageFormats();
    if(!formats.contains("avif") || !formats.contains("avifs")) {
        std::fprintf(stderr, "Packaged AVIF plugin not available\n");
        return 1;
    }

    const QImage still(samples.filePath("abc_color_irot_alpha_irot.avif"));
    if(still.size() != QSize(256, 512) || !still.hasAlphaChannel()) {
        std::fprintf(stderr, "AVIF rotation or transparency missing\n");
        return 1;
    }

    // Archive pages are decoded from memory, with the suffix supplied by QuickViewer.
    QFile file(samples.filePath("colors-animated-8bpc.avif"));
    if(!file.open(QIODevice::ReadOnly))
        return 1;
    QBuffer buffer;
    buffer.setData(file.readAll());
    QImageReader reader(&buffer, "avifs");
    if(!reader.supportsAnimation() || reader.imageCount() != 5) {
        std::fprintf(stderr, "AVIF sequence not detected\n");
        return 1;
    }
    for(int frame = 0; frame < 5; ++frame) {
        if(reader.read().size() != QSize(150, 150)) {
            std::fprintf(stderr, "Failed to decode AVIF frame %d\n", frame);
            return 1;
        }
    }
    return 0;
}
