cmake_minimum_required(VERSION 3.16)

project(QtSmartVideoAnalyzer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

set(FFMPEG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg" CACHE PATH "FFmpeg root directory")
set(FFMPEG_INCLUDE_DIR "${FFMPEG_ROOT}/include")
set(FFMPEG_LIBRARY_DIR "${FFMPEG_ROOT}/lib")
set(FFMPEG_BINARY_DIR "${FFMPEG_ROOT}/bin")
set(ONNXRUNTIME_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime" CACHE PATH "ONNX Runtime root directory")
set(ONNXRUNTIME_INCLUDE_DIR "${ONNXRUNTIME_ROOT}/include")
set(ONNXRUNTIME_BINARY_DIR "${ONNXRUNTIME_ROOT}/lib")

if (NOT EXISTS "${FFMPEG_INCLUDE_DIR}/libavformat/avformat.h")
    message(FATAL_ERROR "FFmpeg headers were not found under ${FFMPEG_INCLUDE_DIR}")
endif()

if (NOT EXISTS "${ONNXRUNTIME_INCLUDE_DIR}/onnxruntime_cxx_api.h")
    message(FATAL_ERROR "ONNX Runtime headers were not found under ${ONNXRUNTIME_INCLUDE_DIR}")
endif()

if (WIN32 AND NOT EXISTS "${ONNXRUNTIME_BINARY_DIR}/onnxruntime.dll")
    message(FATAL_ERROR "onnxruntime.dll was not found under ${ONNXRUNTIME_BINARY_DIR}")
endif()

add_executable(QtSmartVideoAnalyzer
    src/ffmpeg_decoder.cpp
    src/ffmpeg_info.cpp
    src/inference_worker.cpp
    src/main.cpp
    src/main_window.cpp
    src/onnx_detector.cpp
    src/source_paths.cpp
    src/stream_worker.cpp
    src/video_widget.cpp
    include/detection_result.h
    include/ffmpeg_decoder.h
    include/ffmpeg_info.h
    include/inference_worker.h
    include/main_window.h
    include/onnx_detector.h
    include/source_paths.h
    include/stream_worker.h
    include/video_widget.h
)

target_include_directories(QtSmartVideoAnalyzer
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${FFMPEG_INCLUDE_DIR}
        ${ONNXRUNTIME_INCLUDE_DIR}
)

target_link_directories(QtSmartVideoAnalyzer
    PRIVATE
        ${FFMPEG_LIBRARY_DIR}
)

target_link_libraries(QtSmartVideoAnalyzer
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets
        avformat
        avcodec
        avutil
        swscale
)

add_executable(DecodeSelfTest
    src/decode_self_test.cpp
    src/ffmpeg_decoder.cpp
    src/source_paths.cpp
    include/ffmpeg_decoder.h
    include/source_paths.h
)

add_executable(OnnxSelfTest
    src/onnx_self_test.cpp
    src/ffmpeg_decoder.cpp
    src/onnx_detector.cpp
    src/source_paths.cpp
    include/detection_result.h
    include/ffmpeg_decoder.h
    include/onnx_detector.h
    include/source_paths.h
)

target_include_directories(OnnxSelfTest
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${FFMPEG_INCLUDE_DIR}
        ${ONNXRUNTIME_INCLUDE_DIR}
)

target_link_directories(OnnxSelfTest
    PRIVATE
        ${FFMPEG_LIBRARY_DIR}
)

target_link_libraries(OnnxSelfTest
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets
        avformat
        avcodec
        avutil
        swscale
)

target_include_directories(DecodeSelfTest
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${FFMPEG_INCLUDE_DIR}
)

target_link_directories(DecodeSelfTest
    PRIVATE
        ${FFMPEG_LIBRARY_DIR}
)

target_link_libraries(DecodeSelfTest
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets
        avformat
        avcodec
        avutil
        swscale
)

if (WIN32)
    set_target_properties(QtSmartVideoAnalyzer PROPERTIES
        WIN32_EXECUTABLE TRUE
    )

    file(GLOB FFMPEG_RUNTIME_DLLS CONFIGURE_DEPENDS "${FFMPEG_BINARY_DIR}/*.dll")
    list(FILTER FFMPEG_RUNTIME_DLLS EXCLUDE REGEX ".*/libgcc_s_seh-1\\.dll$")
    list(FILTER FFMPEG_RUNTIME_DLLS EXCLUDE REGEX ".*/libstdc\\+\\+-6\\.dll$")
    list(FILTER FFMPEG_RUNTIME_DLLS EXCLUDE REGEX ".*/libwinpthread-1\\.dll$")

    if (FFMPEG_RUNTIME_DLLS)
        add_custom_command(TARGET QtSmartVideoAnalyzer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${FFMPEG_RUNTIME_DLLS}
                    $<TARGET_FILE_DIR:QtSmartVideoAnalyzer>
            COMMENT "Copying FFmpeg runtime DLLs"
        )

        add_custom_command(TARGET DecodeSelfTest POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${FFMPEG_RUNTIME_DLLS}
                    $<TARGET_FILE_DIR:DecodeSelfTest>
            COMMENT "Copying FFmpeg runtime DLLs for DecodeSelfTest"
        )

        add_custom_command(TARGET OnnxSelfTest POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${FFMPEG_RUNTIME_DLLS}
                    $<TARGET_FILE_DIR:OnnxSelfTest>
            COMMENT "Copying FFmpeg runtime DLLs for OnnxSelfTest"
        )
    endif()

    add_custom_command(TARGET QtSmartVideoAnalyzer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ONNXRUNTIME_BINARY_DIR}/onnxruntime.dll"
                $<TARGET_FILE_DIR:QtSmartVideoAnalyzer>
        COMMENT "Copying ONNX Runtime DLL"
    )

    add_custom_command(TARGET OnnxSelfTest POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ONNXRUNTIME_BINARY_DIR}/onnxruntime.dll"
                $<TARGET_FILE_DIR:OnnxSelfTest>
        COMMENT "Copying ONNX Runtime DLL for OnnxSelfTest"
    )
endif()
