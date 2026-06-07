# ADR 0002: 第一版使用 QImage 显示而不是 QOpenGLWidget

## 状态

Accepted

## 背景

视频显示可以走两条路线：

- `sws_scale -> QImage -> QWidget`
- `YUV420P -> QOpenGLWidget -> shader`

OpenGL 渲染性能更好，但会引入 OpenGL context、线程亲和性、纹理上传和多路显示复杂度。

## 决策

第一版使用：

```text
AVFrame -> sws_scale RGB -> QImage -> QWidget::paintEvent
```

QOpenGLWidget 作为 P2 优化项。

## 后果

优点：

- 更容易跑通 MVP。
- 更容易调试。
- 更快形成可展示版本。

代价：

- CPU 格式转换有开销。
- 多路高分辨率时性能可能不足。

后续如果要优化，再实现 YUV 三平面上传和 shader 转 RGB。
