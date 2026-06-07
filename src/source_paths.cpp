#include "source_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>

QString defaultSampleVideoPath() {
    const QString relativePath = QStringLiteral("resources/samples/test_pattern.mp4");
    const QString appRelativePath =
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral("../") + relativePath);

    if (QFileInfo::exists(appRelativePath)) {
        return QDir::cleanPath(appRelativePath);
    }

    const QString cwdRelativePath = QDir::current().absoluteFilePath(relativePath);
    return QDir::cleanPath(cwdRelativePath);
}

bool isNetworkVideoSource(const QString &source) {
    const QString lower = source.trimmed().toLower();
    return lower.startsWith(QStringLiteral("rtsp://")) ||
           lower.startsWith(QStringLiteral("rtmp://")) ||
           lower.startsWith(QStringLiteral("http://")) ||
           lower.startsWith(QStringLiteral("https://"));
}

QString displayNameForVideoSource(const QString &source) {
    const QString trimmed = source.trimmed();
    if (isNetworkVideoSource(trimmed)) {
        const int schemeEnd = trimmed.indexOf(QStringLiteral("://"));
        return schemeEnd > 0 ? trimmed.left(schemeEnd).toUpper() + QStringLiteral(" stream")
                             : QStringLiteral("network stream");
    }

    const QFileInfo fileInfo(trimmed);
    return fileInfo.fileName().isEmpty() ? QStringLiteral("sample video") : fileInfo.fileName();
}
