#pragma once

#include <QString>

QString defaultSampleVideoPath();
bool isNetworkVideoSource(const QString &source);
QString displayNameForVideoSource(const QString &source);
