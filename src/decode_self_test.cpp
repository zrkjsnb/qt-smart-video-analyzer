#include "ffmpeg_decoder.h"
#include "source_paths.h"

#include <QCoreApplication>
#include <QImage>
#include <QTextStream>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);

    const QStringList arguments = app.arguments();
    const QString source = arguments.size() > 1 ? arguments.at(1) : defaultSampleVideoPath();

    FfmpegDecoder decoder;
    FfmpegDecoder::OpenOptions options;
    if (isNetworkVideoSource(source)) {
        options.enableNetworkTuning = true;
        options.openTimeoutMs = 5000;
        options.readTimeoutMs = 1000;
        options.analyzeDurationUs = 0;
        options.probeSizeBytes = 32768;
        options.maxDelayUs = 100000;
        options.socketBufferSizeBytes = 65536;
        options.rtspTransport = QStringLiteral("tcp");
    }

    QString error;
    if (!decoder.open(source, options, &error)) {
        QTextStream(stderr) << QStringLiteral("Decode self-test open failed: %1\n").arg(error);
        return 1;
    }

    QImage image;
    if (!decoder.readFrame(&image, &error)) {
        QTextStream(stderr) << QStringLiteral("Decode self-test read failed: %1\n").arg(error);
        return 2;
    }

    QTextStream(stdout) << QStringLiteral("Decode self-test OK: frame=%1x%2 source=%3\n")
                               .arg(image.width())
                               .arg(image.height())
                               .arg(source);

    return 0;
}
