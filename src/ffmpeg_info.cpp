#include "ffmpeg_info.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswscale/swscale.h>
}

namespace {

QString formatLibraryVersion(unsigned version) {
    const unsigned major = version >> 16;
    const unsigned minor = (version >> 8) & 0xff;
    const unsigned micro = version & 0xff;
    return QStringLiteral("%1.%2.%3").arg(major).arg(minor).arg(micro);
}

} // namespace

QString ffmpegVersionSummary() {
    return QStringLiteral("FFmpeg %1 | avformat %2 | avcodec %3 | avutil %4 | swscale %5")
        .arg(QString::fromUtf8(av_version_info()))
        .arg(formatLibraryVersion(avformat_version()))
        .arg(formatLibraryVersion(avcodec_version()))
        .arg(formatLibraryVersion(avutil_version()))
        .arg(formatLibraryVersion(swscale_version()));
}
