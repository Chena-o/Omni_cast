#include "ScreenRecorder.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#include <QFile>

// 录屏：H.264 编码后写原始 Annex-B 码流（.h264，VLC/FFmpeg 可播放），
// 不依赖 avformat，避免引入庞大依赖树。
struct ScreenRecorderPriv {
    QFile file;
};

ScreenRecorder::ScreenRecorder(QObject* parent) : QObject(parent) {}
ScreenRecorder::~ScreenRecorder() { stop(); }

bool ScreenRecorder::start(const QString& path, int width, int height, int fps) {
    if (m_recording) stop();
    m_width = width; m_height = height; m_pts = 0;

    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!codec) codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    if (!codec) return false;
    m_codec = avcodec_alloc_context3(codec);
    m_codec->width = width; m_codec->height = height;
    m_codec->time_base = {1, fps};
    m_codec->framerate = {fps, 1};
    m_codec->pix_fmt = AV_PIX_FMT_YUV420P;
    m_codec->bit_rate = 4000000;
    m_codec->flags &= ~AV_CODEC_FLAG_GLOBAL_HEADER;  // SPS/PPS 带内
    if (avcodec_open2(m_codec, codec, nullptr) < 0) { cleanup(); return false; }

    m_file = new QFile(path);
    if (!m_file->open(QIODevice::WriteOnly)) { cleanup(); return false; }

    m_frame = av_frame_alloc();
    m_frame->format = AV_PIX_FMT_YUV420P;
    m_frame->width = width; m_frame->height = height;
    av_frame_get_buffer(m_frame, 0);
    m_pkt = av_packet_alloc();
    m_recording = true;
    return true;
}

void ScreenRecorder::feed(const QImage& frame) {
    if (!m_recording || frame.isNull()) return;
    QImage rgb = frame.convertToFormat(QImage::Format_RGB888);
    if (!m_sws) {
        m_sws = sws_getContext(rgb.width(), rgb.height(), AV_PIX_FMT_RGB24,
                               m_width, m_height, AV_PIX_FMT_YUV420P,
                               SWS_BILINEAR, nullptr, nullptr, nullptr);
    }
    const uint8_t* src[1] = { rgb.constBits() };
    int srcStride[1] = { static_cast<int>(rgb.bytesPerLine()) };
    sws_scale(m_sws, src, srcStride, 0, rgb.height(), m_frame->data, m_frame->linesize);
    m_frame->pts = m_pts++;

    if (avcodec_send_frame(m_codec, m_frame) < 0) return;
    while (avcodec_receive_packet(m_codec, m_pkt) == 0) {
        m_file->write(reinterpret_cast<const char*>(m_pkt->data), m_pkt->size);
        av_packet_unref(m_pkt);
    }
}

void ScreenRecorder::stop() {
    if (!m_recording) { cleanup(); return; }
    m_recording = false;
    if (m_codec) {
        avcodec_send_frame(m_codec, nullptr);
        while (avcodec_receive_packet(m_codec, m_pkt) == 0) {
            m_file->write(reinterpret_cast<const char*>(m_pkt->data), m_pkt->size);
            av_packet_unref(m_pkt);
        }
    }
    cleanup();
}

void ScreenRecorder::cleanup() {
    if (m_sws) { sws_freeContext(m_sws); m_sws = nullptr; }
    if (m_frame) av_frame_free(&m_frame);
    if (m_pkt) av_packet_free(&m_pkt);
    if (m_codec) avcodec_free_context(&m_codec);
    if (m_file) { m_file->close(); delete m_file; m_file = nullptr; }
}