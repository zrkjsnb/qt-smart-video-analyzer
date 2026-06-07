#include "ffmpeg_decoder.h"

#include <QElapsedTimer>
#include <QFile>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/rational.h>
#include <libswscale/swscale.h>
}

namespace {

QString ffmpegErrorToString(int errorCode) {
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(errorCode, buffer, sizeof(buffer));
    return QString::fromUtf8(buffer);
}

void setError(QString *errorMessage, const QString &message) {
    if (errorMessage) {
        *errorMessage = message;
    }
}

} // namespace

struct FfmpegDecoder::Impl {
    AVFormatContext *formatContext = nullptr;
    AVCodecContext *codecContext = nullptr;
    AVPacket *packet = nullptr;
    AVFrame *frame = nullptr;
    SwsContext *swsContext = nullptr;
    int videoStreamIndex = -1;
    QString source;
    FfmpegDecoder::OpenOptions options;
    int width = 0;
    int height = 0;
    double fps = 0.0;
    int activeTimeoutMs = 0;
    QElapsedTimer ioTimer;
    std::atomic_bool interruptRequested{false};
    bool draining = false;
    bool endOfStream = false;
};

namespace {

void applyNetworkOptions(AVDictionary **dictionary, const FfmpegDecoder::OpenOptions &options) {
    if (!options.enableNetworkTuning) {
        return;
    }

    if (!options.rtspTransport.isEmpty()) {
        av_dict_set(dictionary, "rtsp_transport", options.rtspTransport.toUtf8().constData(), 0);
    }

    const QByteArray timeoutUs = QByteArray::number(qMax(options.openTimeoutMs, options.readTimeoutMs) * 1000);
    const QByteArray analyzeDurationUs = QByteArray::number(options.analyzeDurationUs);
    const QByteArray probeSizeBytes = QByteArray::number(options.probeSizeBytes);
    const QByteArray maxDelayUs = QByteArray::number(options.maxDelayUs);
    const QByteArray socketBufferSizeBytes = QByteArray::number(options.socketBufferSizeBytes);

    av_dict_set(dictionary, "stimeout", timeoutUs.constData(), 0);
    av_dict_set(dictionary, "timeout", timeoutUs.constData(), 0);
    av_dict_set(dictionary, "analyzeduration", analyzeDurationUs.constData(), 0);
    av_dict_set(dictionary, "probesize", probeSizeBytes.constData(), 0);
    av_dict_set(dictionary, "reorder_queue_size", "0", 0);
    av_dict_set(dictionary, "buffer_size", socketBufferSizeBytes.constData(), 0);
    av_dict_set(dictionary, "avioflags", "direct", 0);
    av_dict_set(dictionary, "fflags", "nobuffer", 0);
    av_dict_set(dictionary, "flags", "low_delay", 0);
    av_dict_set(dictionary, "max_delay", maxDelayUs.constData(), 0);
}

bool isInterruptedError(int errorCode) {
    return errorCode == AVERROR_EXIT;
}

} // namespace

int FfmpegDecoder::interruptCallback(void *opaque) {
    auto *impl = static_cast<Impl *>(opaque);
    if (!impl) {
        return 0;
    }

    if (impl->interruptRequested.load(std::memory_order_relaxed)) {
        return 1;
    }

    if (impl->activeTimeoutMs > 0 &&
        impl->ioTimer.isValid() &&
        impl->ioTimer.elapsed() > impl->activeTimeoutMs) {
        return 1;
    }

    return 0;
}

FfmpegDecoder::FfmpegDecoder()
    : m_impl(std::make_unique<Impl>()) {
    avformat_network_init();
}

FfmpegDecoder::~FfmpegDecoder() {
    close();
    avformat_network_deinit();
}

bool FfmpegDecoder::open(const QString &source, QString *errorMessage) {
    return open(source, OpenOptions{}, errorMessage);
}

bool FfmpegDecoder::open(const QString &source, const OpenOptions &options, QString *errorMessage) {
    close();

    m_impl->source = source;
    m_impl->options = options;
    m_impl->endOfStream = false;
    m_impl->draining = false;
    m_impl->interruptRequested.store(false, std::memory_order_relaxed);

    m_impl->formatContext = avformat_alloc_context();
    if (!m_impl->formatContext) {
        setError(errorMessage, QStringLiteral("Allocate format context failed"));
        return false;
    }

    m_impl->formatContext->interrupt_callback.callback = &FfmpegDecoder::interruptCallback;
    m_impl->formatContext->interrupt_callback.opaque = m_impl.get();

    AVDictionary *formatOptions = nullptr;
    applyNetworkOptions(&formatOptions, options);

    const QByteArray encodedSource = QFile::encodeName(source);
    m_impl->activeTimeoutMs = options.openTimeoutMs;
    m_impl->ioTimer.restart();
    int ret = avformat_open_input(&m_impl->formatContext, encodedSource.constData(), nullptr, &formatOptions);
    av_dict_free(&formatOptions);
    m_impl->activeTimeoutMs = 0;
    if (ret < 0) {
        const QString reason = isInterruptedError(ret) ? QStringLiteral("interrupted or timed out")
                                                       : ffmpegErrorToString(ret);
        setError(errorMessage, QStringLiteral("Open input failed: %1").arg(reason));
        close();
        return false;
    }

    m_impl->activeTimeoutMs = options.openTimeoutMs;
    m_impl->ioTimer.restart();
    ret = avformat_find_stream_info(m_impl->formatContext, nullptr);
    m_impl->activeTimeoutMs = 0;
    if (ret < 0) {
        const QString reason = isInterruptedError(ret) ? QStringLiteral("interrupted or timed out")
                                                       : ffmpegErrorToString(ret);
        setError(errorMessage, QStringLiteral("Find stream info failed: %1").arg(reason));
        close();
        return false;
    }

    ret = av_find_best_stream(m_impl->formatContext, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (ret < 0) {
        setError(errorMessage, QStringLiteral("No video stream found: %1").arg(ffmpegErrorToString(ret)));
        close();
        return false;
    }

    m_impl->videoStreamIndex = ret;
    AVStream *videoStream = m_impl->formatContext->streams[m_impl->videoStreamIndex];
    const AVCodecParameters *codecParameters = videoStream->codecpar;
    const AVCodec *decoder = avcodec_find_decoder(codecParameters->codec_id);
    if (!decoder) {
        setError(errorMessage, QStringLiteral("No decoder found for video stream"));
        close();
        return false;
    }

    m_impl->codecContext = avcodec_alloc_context3(decoder);
    if (!m_impl->codecContext) {
        setError(errorMessage, QStringLiteral("Allocate codec context failed"));
        close();
        return false;
    }

    ret = avcodec_parameters_to_context(m_impl->codecContext, codecParameters);
    if (ret < 0) {
        setError(errorMessage, QStringLiteral("Copy codec parameters failed: %1").arg(ffmpegErrorToString(ret)));
        close();
        return false;
    }

    if (options.enableNetworkTuning) {
        m_impl->codecContext->flags |= AV_CODEC_FLAG_LOW_DELAY;
        m_impl->codecContext->thread_count = 1;
    }

    ret = avcodec_open2(m_impl->codecContext, decoder, nullptr);
    if (ret < 0) {
        setError(errorMessage, QStringLiteral("Open decoder failed: %1").arg(ffmpegErrorToString(ret)));
        close();
        return false;
    }

    m_impl->packet = av_packet_alloc();
    m_impl->frame = av_frame_alloc();
    if (!m_impl->packet || !m_impl->frame) {
        setError(errorMessage, QStringLiteral("Allocate packet/frame failed"));
        close();
        return false;
    }

    m_impl->width = m_impl->codecContext->width;
    m_impl->height = m_impl->codecContext->height;

    const AVRational guessedRate = av_guess_frame_rate(m_impl->formatContext, videoStream, nullptr);
    if (guessedRate.num > 0 && guessedRate.den > 0) {
        m_impl->fps = av_q2d(guessedRate);
    }

    return true;
}

void FfmpegDecoder::close() {
    if (!m_impl) {
        return;
    }

    if (m_impl->swsContext) {
        sws_freeContext(m_impl->swsContext);
        m_impl->swsContext = nullptr;
    }

    if (m_impl->frame) {
        av_frame_free(&m_impl->frame);
    }

    if (m_impl->packet) {
        av_packet_free(&m_impl->packet);
    }

    if (m_impl->codecContext) {
        avcodec_free_context(&m_impl->codecContext);
    }

    if (m_impl->formatContext) {
        avformat_close_input(&m_impl->formatContext);
    }

    m_impl->videoStreamIndex = -1;
    m_impl->width = 0;
    m_impl->height = 0;
    m_impl->fps = 0.0;
    m_impl->activeTimeoutMs = 0;
    m_impl->ioTimer.invalidate();
    m_impl->draining = false;
    m_impl->endOfStream = false;
}

void FfmpegDecoder::requestInterrupt() {
    if (m_impl) {
        m_impl->interruptRequested.store(true, std::memory_order_relaxed);
    }
}

void FfmpegDecoder::clearInterrupt() {
    if (m_impl) {
        m_impl->interruptRequested.store(false, std::memory_order_relaxed);
    }
}

bool FfmpegDecoder::readFrame(QImage *image, QString *errorMessage) {
    if (!image) {
        setError(errorMessage, QStringLiteral("Output image is null"));
        return false;
    }

    if (!isOpen()) {
        setError(errorMessage, QStringLiteral("Decoder is not open"));
        return false;
    }

    while (true) {
        const ReceiveResult receiveResult = receiveDecodedFrame(image, errorMessage);
        if (receiveResult == ReceiveResult::FrameReady) {
            return true;
        }
        if (receiveResult == ReceiveResult::Error) {
            return false;
        }
        if (receiveResult == ReceiveResult::EndOfStream) {
            m_impl->endOfStream = true;
            setError(errorMessage, QStringLiteral("End of stream"));
            return false;
        }

        m_impl->activeTimeoutMs = m_impl->options.readTimeoutMs;
        m_impl->ioTimer.restart();
        const int readResult = av_read_frame(m_impl->formatContext, m_impl->packet);
        m_impl->activeTimeoutMs = 0;
        if (readResult == AVERROR_EOF) {
            if (!m_impl->draining) {
                avcodec_send_packet(m_impl->codecContext, nullptr);
                m_impl->draining = true;
                continue;
            }

            m_impl->endOfStream = true;
            setError(errorMessage, QStringLiteral("End of stream"));
            return false;
        }

        if (readResult < 0) {
            const QString reason = isInterruptedError(readResult) ? QStringLiteral("interrupted or timed out")
                                                                  : ffmpegErrorToString(readResult);
            setError(errorMessage, QStringLiteral("Read frame failed: %1").arg(reason));
            return false;
        }

        if (m_impl->packet->stream_index != m_impl->videoStreamIndex) {
            av_packet_unref(m_impl->packet);
            continue;
        }

        const int sendResult = avcodec_send_packet(m_impl->codecContext, m_impl->packet);
        av_packet_unref(m_impl->packet);

        if (sendResult == AVERROR(EAGAIN)) {
            continue;
        }

        if (sendResult < 0) {
            setError(errorMessage, QStringLiteral("Send packet failed: %1").arg(ffmpegErrorToString(sendResult)));
            return false;
        }
    }
}

bool FfmpegDecoder::isOpen() const {
    return m_impl && m_impl->formatContext && m_impl->codecContext;
}

bool FfmpegDecoder::isEndOfStream() const {
    return m_impl && m_impl->endOfStream;
}

QString FfmpegDecoder::source() const {
    return m_impl ? m_impl->source : QString();
}

int FfmpegDecoder::width() const {
    return m_impl ? m_impl->width : 0;
}

int FfmpegDecoder::height() const {
    return m_impl ? m_impl->height : 0;
}

double FfmpegDecoder::fps() const {
    return m_impl ? m_impl->fps : 0.0;
}

FfmpegDecoder::ReceiveResult FfmpegDecoder::receiveDecodedFrame(QImage *image, QString *errorMessage) {
    const int receiveResult = avcodec_receive_frame(m_impl->codecContext, m_impl->frame);
    if (receiveResult == 0) {
        const bool converted = convertCurrentFrame(image, errorMessage);
        av_frame_unref(m_impl->frame);
        return converted ? ReceiveResult::FrameReady : ReceiveResult::Error;
    }

    if (receiveResult == AVERROR(EAGAIN)) {
        return ReceiveResult::NeedMoreData;
    }

    if (receiveResult == AVERROR_EOF) {
        return ReceiveResult::EndOfStream;
    }

    setError(errorMessage, QStringLiteral("Receive frame failed: %1").arg(ffmpegErrorToString(receiveResult)));
    return ReceiveResult::Error;
}

bool FfmpegDecoder::convertCurrentFrame(QImage *image, QString *errorMessage) {
    const int frameWidth = m_impl->frame->width;
    const int frameHeight = m_impl->frame->height;
    const auto sourceFormat = static_cast<AVPixelFormat>(m_impl->frame->format);

    if (frameWidth <= 0 || frameHeight <= 0) {
        setError(errorMessage, QStringLiteral("Invalid decoded frame size"));
        return false;
    }

    m_impl->swsContext = sws_getCachedContext(
        m_impl->swsContext,
        frameWidth,
        frameHeight,
        sourceFormat,
        frameWidth,
        frameHeight,
        AV_PIX_FMT_RGB24,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr);

    if (!m_impl->swsContext) {
        setError(errorMessage, QStringLiteral("Create sws context failed"));
        return false;
    }

    QImage converted(frameWidth, frameHeight, QImage::Format_RGB888);
    uint8_t *dstData[4] = {converted.bits(), nullptr, nullptr, nullptr};
    int dstLineSize[4] = {converted.bytesPerLine(), 0, 0, 0};

    const int scaledHeight = sws_scale(
        m_impl->swsContext,
        m_impl->frame->data,
        m_impl->frame->linesize,
        0,
        frameHeight,
        dstData,
        dstLineSize);

    if (scaledHeight != frameHeight) {
        setError(errorMessage, QStringLiteral("Scale frame failed"));
        return false;
    }

    *image = converted;
    return true;
}
