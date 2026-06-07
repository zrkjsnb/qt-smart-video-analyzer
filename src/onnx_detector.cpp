#include "onnx_detector.h"

#if defined(__MINGW32__) && !defined(_stdcall)
#define _stdcall __stdcall
#endif

#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#undef ORT_API_MANUAL_INIT

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace {

constexpr int kDefaultInputSize = 640;
constexpr float kNmsThreshold = 0.45f;
constexpr int kMaxDetections = 50;

const char *kCocoClasses[] = {
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck",
    "boat", "traffic light", "fire hydrant", "stop sign", "parking meter", "bench",
    "bird", "cat", "dog", "horse", "sheep", "cow", "elephant", "bear", "zebra",
    "giraffe", "backpack", "umbrella", "handbag", "tie", "suitcase", "frisbee",
    "skis", "snowboard", "sports ball", "kite", "baseball bat", "baseball glove",
    "skateboard", "surfboard", "tennis racket", "bottle", "wine glass", "cup",
    "fork", "knife", "spoon", "bowl", "banana", "apple", "sandwich", "orange",
    "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair", "couch",
    "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse",
    "remote", "keyboard", "cell phone", "microwave", "oven", "toaster", "sink",
    "refrigerator", "book", "clock", "vase", "scissors", "teddy bear", "hair drier",
    "toothbrush"
};

struct LetterboxInfo {
    int inputWidth = kDefaultInputSize;
    int inputHeight = kDefaultInputSize;
    int originalWidth = 0;
    int originalHeight = 0;
    float scale = 1.0f;
    float padX = 0.0f;
    float padY = 0.0f;
};

struct Candidate {
    DetectionResult result;
    int classId = -1;
};

using OrtGetApiBaseFn = const OrtApiBase *(ORT_API_CALL *)(void);

QString defaultOnnxRuntimeDllPath() {
    // Try the executable directory first (CMake POST_BUILD copies onnxruntime.dll there).
    const QString exeDirPath = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/onnxruntime.dll"));
    if (QFileInfo::exists(exeDirPath)) {
        return exeDirPath;
    }
    // Fallback: project-relative path for command-line tools run from the repo root.
    return QFileInfo(QStringLiteral("third_party/onnxruntime/lib/onnxruntime.dll")).absoluteFilePath();
}

QString classNameForId(int classId) {
    if (classId >= 0 && classId < static_cast<int>(std::size(kCocoClasses))) {
        return QString::fromLatin1(kCocoClasses[classId]);
    }
    return QStringLiteral("class-%1").arg(classId);
}

float intersectionOverUnion(const QRectF &a, const QRectF &b) {
    const QRectF intersection = a.intersected(b);
    if (intersection.isEmpty()) {
        return 0.0f;
    }

    const double interArea = intersection.width() * intersection.height();
    const double unionArea = a.width() * a.height() + b.width() * b.height() - interArea;
    if (unionArea <= 0.0) {
        return 0.0f;
    }
    return static_cast<float>(interArea / unionArea);
}

QString shapeToString(const std::vector<int64_t> &shape) {
    QStringList parts;
    for (int64_t dim : shape) {
        parts.push_back(QString::number(dim));
    }
    return QStringLiteral("[%1]").arg(parts.join(QStringLiteral(",")));
}

std::vector<float> preprocess(const QImage &image, const LetterboxInfo &info) {
    std::vector<float> tensor(static_cast<size_t>(3 * info.inputWidth * info.inputHeight), 114.0f / 255.0f);
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);

    const int resizedWidth = qMax(1, static_cast<int>(std::round(info.originalWidth * info.scale)));
    const int resizedHeight = qMax(1, static_cast<int>(std::round(info.originalHeight * info.scale)));
    const QImage resized = rgb.scaled(resizedWidth, resizedHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int offsetX = static_cast<int>(std::round(info.padX));
    const int offsetY = static_cast<int>(std::round(info.padY));

    const size_t planeSize = static_cast<size_t>(info.inputWidth * info.inputHeight);
    for (int y = 0; y < resized.height(); ++y) {
        const uchar *line = resized.constScanLine(y);
        const int dstY = y + offsetY;
        if (dstY < 0 || dstY >= info.inputHeight) {
            continue;
        }

        for (int x = 0; x < resized.width(); ++x) {
            const int dstX = x + offsetX;
            if (dstX < 0 || dstX >= info.inputWidth) {
                continue;
            }

            const size_t dstIndex = static_cast<size_t>(dstY * info.inputWidth + dstX);
            tensor[dstIndex] = line[x * 3 + 2] / 255.0f;
            tensor[planeSize + dstIndex] = line[x * 3 + 1] / 255.0f;
            tensor[planeSize * 2 + dstIndex] = line[x * 3 + 0] / 255.0f;
        }
    }

    return tensor;
}

DetectionResult toDetection(float cx, float cy, float w, float h, int classId, float score, const LetterboxInfo &info) {
    if (std::max({std::abs(cx), std::abs(cy), std::abs(w), std::abs(h)}) <= 2.0f) {
        cx *= info.inputWidth;
        w *= info.inputWidth;
        cy *= info.inputHeight;
        h *= info.inputHeight;
    }

    const float left = (cx - w * 0.5f - info.padX) / info.scale;
    const float top = (cy - h * 0.5f - info.padY) / info.scale;
    const float right = (cx + w * 0.5f - info.padX) / info.scale;
    const float bottom = (cy + h * 0.5f - info.padY) / info.scale;

    DetectionResult detection;
    detection.normalizedBox = QRectF(left / info.originalWidth,
                                     top / info.originalHeight,
                                     (right - left) / info.originalWidth,
                                     (bottom - top) / info.originalHeight)
                                  .normalized()
                                  .intersected(QRectF(0.0, 0.0, 1.0, 1.0));
    detection.label = classNameForId(classId);
    detection.confidence = score;
    return detection;
}

DetectionResults applyNms(std::vector<Candidate> candidates) {
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        return a.result.confidence > b.result.confidence;
    });

    DetectionResults results;
    std::vector<bool> suppressed(candidates.size(), false);
    for (size_t i = 0; i < candidates.size() && results.size() < kMaxDetections; ++i) {
        if (suppressed[i] || candidates[i].result.normalizedBox.isEmpty()) {
            continue;
        }

        results.push_back(candidates[i].result);
        for (size_t j = i + 1; j < candidates.size(); ++j) {
            if (!suppressed[j] &&
                candidates[i].classId == candidates[j].classId &&
                intersectionOverUnion(candidates[i].result.normalizedBox, candidates[j].result.normalizedBox) > kNmsThreshold) {
                suppressed[j] = true;
            }
        }
    }

    return results;
}

} // namespace

struct OnnxDetector::Impl {
    QLibrary runtimeLibrary;
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::SessionOptions> sessionOptions;
    std::unique_ptr<Ort::Session> session;
    std::string inputName;
    std::string outputName;
    std::vector<int64_t> inputShape;
    std::vector<int64_t> outputShape;
    int inputWidth = kDefaultInputSize;
    int inputHeight = kDefaultInputSize;
    QString summary;
};

OnnxDetector::OnnxDetector()
    : m_impl(std::make_unique<Impl>()) {}

OnnxDetector::~OnnxDetector() = default;

bool OnnxDetector::open(const QString &modelPath, QString *errorMessage) {
    if (isReady()) {
        return true;
    }

    const QFileInfo modelInfo(modelPath);
    if (!modelInfo.exists()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ONNX model not found: %1").arg(QDir::toNativeSeparators(modelInfo.absoluteFilePath()));
        }
        return false;
    }

    m_impl->runtimeLibrary.setFileName(defaultOnnxRuntimeDllPath());
    if (!m_impl->runtimeLibrary.load()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Load onnxruntime.dll failed: %1").arg(m_impl->runtimeLibrary.errorString());
        }
        return false;
    }

    auto getApiBase = reinterpret_cast<OrtGetApiBaseFn>(m_impl->runtimeLibrary.resolve("OrtGetApiBase"));
    if (!getApiBase) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("OrtGetApiBase symbol not found in onnxruntime.dll");
        }
        return false;
    }

    Ort::InitApi(getApiBase()->GetApi(ORT_API_VERSION));

    try {
        m_impl->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "QtSmartVideoAnalyzer");
        m_impl->sessionOptions = std::make_unique<Ort::SessionOptions>();
        m_impl->sessionOptions->SetIntraOpNumThreads(1);
        m_impl->sessionOptions->SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);

        const std::wstring wideModelPath = modelInfo.absoluteFilePath().toStdWString();
        m_impl->session = std::make_unique<Ort::Session>(*m_impl->env, wideModelPath.c_str(), *m_impl->sessionOptions);

        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = m_impl->session->GetInputNameAllocated(0, allocator);
        auto outputName = m_impl->session->GetOutputNameAllocated(0, allocator);
        m_impl->inputName = inputName.get();
        m_impl->outputName = outputName.get();

        m_impl->inputShape = m_impl->session->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        m_impl->outputShape = m_impl->session->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();

        if (m_impl->inputShape.size() == 4) {
            m_impl->inputHeight = static_cast<int>(m_impl->inputShape[2] > 0 ? m_impl->inputShape[2] : kDefaultInputSize);
            m_impl->inputWidth = static_cast<int>(m_impl->inputShape[3] > 0 ? m_impl->inputShape[3] : kDefaultInputSize);
        }

        m_impl->summary = QStringLiteral("ONNX Runtime ready: input %1, output %2")
                              .arg(shapeToString(m_impl->inputShape))
                              .arg(shapeToString(m_impl->outputShape));
        return true;
    } catch (const Ort::Exception &ex) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ONNX Runtime error: %1").arg(QString::fromUtf8(ex.what()));
        }
    } catch (const std::exception &ex) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ONNX detector error: %1").arg(QString::fromUtf8(ex.what()));
        }
    }

    m_impl->session.reset();
    return false;
}

bool OnnxDetector::isReady() const {
    return static_cast<bool>(m_impl->session);
}

QString OnnxDetector::modelSummary() const {
    return m_impl->summary;
}

DetectionResults OnnxDetector::detect(const QImage &image,
                                      float confidenceThreshold,
                                      qint64 *elapsedMs,
                                      QString *errorMessage) {
    if (!isReady()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ONNX detector is not ready");
        }
        return {};
    }

    if (image.isNull()) {
        return {};
    }

    QElapsedTimer timer;
    timer.start();

    LetterboxInfo info;
    info.inputWidth = m_impl->inputWidth;
    info.inputHeight = m_impl->inputHeight;
    info.originalWidth = image.width();
    info.originalHeight = image.height();
    info.scale = std::min(info.inputWidth / static_cast<float>(info.originalWidth),
                          info.inputHeight / static_cast<float>(info.originalHeight));
    info.padX = (info.inputWidth - info.originalWidth * info.scale) * 0.5f;
    info.padY = (info.inputHeight - info.originalHeight * info.scale) * 0.5f;

    std::vector<float> inputTensor = preprocess(image, info);
    std::array<int64_t, 4> inputShape = {1, 3, info.inputHeight, info.inputWidth};

    try {
        Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value inputValue = Ort::Value::CreateTensor<float>(
            memoryInfo, inputTensor.data(), inputTensor.size(), inputShape.data(), inputShape.size());

        const char *inputNames[] = {m_impl->inputName.c_str()};
        const char *outputNames[] = {m_impl->outputName.c_str()};
        auto outputValues = m_impl->session->Run(
            Ort::RunOptions{nullptr}, inputNames, &inputValue, 1, outputNames, 1);

        const float *output = outputValues.front().GetTensorData<float>();
        const std::vector<int64_t> shape = outputValues.front().GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() != 3) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Unexpected YOLO output rank: %1").arg(shape.size());
            }
            return {};
        }

        const int dim1 = static_cast<int>(shape[1]);
        const int dim2 = static_cast<int>(shape[2]);
        const bool channelFirst = dim1 < dim2;
        const int attributes = channelFirst ? dim1 : dim2;
        const int boxes = channelFirst ? dim2 : dim1;
        if (attributes < 5) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Unexpected YOLO attributes: %1").arg(attributes);
            }
            return {};
        }

        auto valueAt = [output, channelFirst, boxes, attributes](int boxIndex, int attrIndex) -> float {
            return channelFirst ? output[attrIndex * boxes + boxIndex] : output[boxIndex * attributes + attrIndex];
        };

        std::vector<Candidate> candidates;
        candidates.reserve(static_cast<size_t>(boxes / 8));
        for (int i = 0; i < boxes; ++i) {
            int bestClass = -1;
            float bestScore = 0.0f;
            for (int c = 4; c < attributes; ++c) {
                const float score = valueAt(i, c);
                if (score > bestScore) {
                    bestScore = score;
                    bestClass = c - 4;
                }
            }

            if (bestScore < confidenceThreshold) {
                continue;
            }

            Candidate candidate;
            candidate.classId = bestClass;
            candidate.result = toDetection(valueAt(i, 0), valueAt(i, 1), valueAt(i, 2), valueAt(i, 3), bestClass, bestScore, info);
            if (!candidate.result.normalizedBox.isEmpty()) {
                candidates.push_back(candidate);
            }
        }

        DetectionResults results = applyNms(std::move(candidates));
        if (elapsedMs) {
            *elapsedMs = timer.elapsed();
        }
        return results;
    } catch (const Ort::Exception &ex) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ONNX inference error: %1").arg(QString::fromUtf8(ex.what()));
        }
    }

    if (elapsedMs) {
        *elapsedMs = timer.elapsed();
    }
    return {};
}
