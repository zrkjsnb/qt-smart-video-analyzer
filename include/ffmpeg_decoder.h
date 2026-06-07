#pragma once

#include <QImage>
#include <QString>

#include <atomic>
#include <memory>

class FfmpegDecoder {
public:
    struct OpenOptions {
        bool enableNetworkTuning = false;
        int openTimeoutMs = 0;
        int readTimeoutMs = 0;
        int analyzeDurationUs = 0;
        int probeSizeBytes = 32768;
        int maxDelayUs = 100000;
        int socketBufferSizeBytes = 65536;
        QString rtspTransport = QStringLiteral("tcp");
    };

    FfmpegDecoder();
    ~FfmpegDecoder();

    FfmpegDecoder(const FfmpegDecoder &) = delete;
    FfmpegDecoder &operator=(const FfmpegDecoder &) = delete;

    bool open(const QString &source, QString *errorMessage = nullptr);
    bool open(const QString &source, const OpenOptions &options, QString *errorMessage = nullptr);
    void close();
    void requestInterrupt();
    void clearInterrupt();

    bool readFrame(QImage *image, QString *errorMessage = nullptr);
    bool isOpen() const;
    bool isEndOfStream() const;

    QString source() const;
    int width() const;
    int height() const;
    double fps() const;

private:
    enum class ReceiveResult {
        FrameReady,
        NeedMoreData,
        EndOfStream,
        Error
    };

    static int interruptCallback(void *opaque);
    ReceiveResult receiveDecodedFrame(QImage *image, QString *errorMessage);
    bool convertCurrentFrame(QImage *image, QString *errorMessage);

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
