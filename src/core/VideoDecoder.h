#pragma once

#include <QObject>
#include <QImage>
#include <QByteArray>

// FFmpeg 前向声明
struct AVCodecContext;
struct AVCodecParserContext;
struct AVFrame;
struct SwsContext;
struct AVPacket;

// H.264 码流解码：把码流解码为 RGB 帧（QImage）
class VideoDecoder : public QObject {
    Q_OBJECT
public:
    explicit VideoDecoder(QObject* parent = nullptr);
    ~VideoDecoder() override;

    // 初始化解码器（创建 H.264 解码器与颜色转换上下文）
    bool open();
    void close();

    // 喂入一段 H.264 码流；解码出的帧通过 frameDecoded 信号发出
    void feed(const QByteArray& h264Data);

    bool isOpen() const;

signals:
    void frameDecoded(const QImage& frame);

private:
    QImage decodeFrame(AVFrame* frame);

    AVCodecContext* m_codecCtx = nullptr;
    AVCodecParserContext* m_parser = nullptr;
    AVFrame* m_frame = nullptr;
    AVFrame* m_rgbFrame = nullptr;
    SwsContext* m_swsCtx = nullptr;
    int m_swsW = 0;
    int m_swsH = 0;
    int m_swsFmt = -1;
    AVPacket* m_packet = nullptr;
    bool m_open = false;
};
