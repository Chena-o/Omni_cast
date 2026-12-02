#pragma once

#include <QObject>
#include <QImage>
#include <QString>

struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;
class QFile;

// 客户端录屏：H.264 编码写原始码流（.h264），不依赖 avformat
class ScreenRecorder : public QObject {
    Q_OBJECT
public:
    explicit ScreenRecorder(QObject* parent = nullptr);
    ~ScreenRecorder() override;

    bool start(const QString& path, int width, int height, int fps = 15);
    void feed(const QImage& frame);
    void stop();
    bool isRecording() const { return m_recording; }

private:
    void cleanup();
    bool m_recording = false;
    AVCodecContext* m_codec = nullptr;
    AVFrame* m_frame = nullptr;
    AVPacket* m_pkt = nullptr;
    SwsContext* m_sws = nullptr;
    QFile* m_file = nullptr;
    int64_t m_pts = 0;
    int m_width = 0, m_height = 0;
};