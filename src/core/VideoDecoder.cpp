#include "VideoDecoder.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

VideoDecoder::VideoDecoder(QObject* parent) : QObject(parent) {}

VideoDecoder::~VideoDecoder() {
    close();
}

bool VideoDecoder::open() {
    if (m_open) {
        return true;
    }

    const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!codec) {
        return false;
    }
    m_parser = av_parser_init(codec->id);
    if (!m_parser) {
        return false;
    }
    m_codecCtx = avcodec_alloc_context3(codec);
    if (!m_codecCtx) {
        close();
        return false;
    }
    if (avcodec_open2(m_codecCtx, codec, nullptr) < 0) {
        close();
        return false;
    }
    m_packet = av_packet_alloc();
    m_frame = av_frame_alloc();
    m_rgbFrame = av_frame_alloc();
    if (!m_packet || !m_frame || !m_rgbFrame) {
        close();
        return false;
    }
    m_open = true;
    return true;
}

void VideoDecoder::close() {
    if (m_swsCtx) {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }
    if (m_rgbFrame) {
        av_frame_free(&m_rgbFrame);
    }
    if (m_frame) {
        av_frame_free(&m_frame);
    }
    if (m_packet) {
        av_packet_free(&m_packet);
    }
    if (m_codecCtx) {
        avcodec_free_context(&m_codecCtx);
    }
    if (m_parser) {
        av_parser_close(m_parser);
        m_parser = nullptr;
    }
    m_open = false;
}

bool VideoDecoder::isOpen() const {
    return m_open;
}

void VideoDecoder::feed(const QByteArray& h264Data) {
    if (!m_open) {
        return;
    }

    const uint8_t* data = reinterpret_cast<const uint8_t*>(h264Data.constData());
    int size = h264Data.size();

    while (size > 0) {
        const int ret = av_parser_parse2(m_parser, m_codecCtx,
                                         &m_packet->data, &m_packet->size,
                                         data, size, AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (ret < 0) {
            return;
        }
        data += ret;
        size -= ret;

        if (m_packet->size > 0) {
            if (avcodec_send_packet(m_codecCtx, m_packet) == 0) {
                while (avcodec_receive_frame(m_codecCtx, m_frame) == 0) {
                    const QImage img = decodeFrame(m_frame);
                    if (!img.isNull()) {
                        emit frameDecoded(img);
                    }
                    av_frame_unref(m_frame);
                }
            }
        }
    }
}

QImage VideoDecoder::decodeFrame(AVFrame* frame) {
    const int width = frame->width;
    const int height = frame->height;
    const int fmt = frame->format;

    // 分辨率/像素格式变化（如设备旋转）时重建转换上下文与输出缓冲
    if (!m_swsCtx || m_swsW != width || m_swsH != height || m_swsFmt != fmt) {
        if (m_swsCtx) {
            sws_freeContext(m_swsCtx);
            m_swsCtx = nullptr;
        }
        if (m_rgbFrame->data[0]) {
            av_freep(&m_rgbFrame->data[0]);
            m_rgbFrame->data[0] = nullptr;
        }
        m_swsCtx = sws_getContext(width, height,
                                  static_cast<AVPixelFormat>(fmt),
                                  width, height, AV_PIX_FMT_RGB24,
                                  SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_swsCtx) {
            return QImage();
        }
        av_image_alloc(m_rgbFrame->data, m_rgbFrame->linesize,
                       width, height, AV_PIX_FMT_RGB24, 1);
        m_rgbFrame->width = width;
        m_rgbFrame->height = height;
        m_rgbFrame->format = AV_PIX_FMT_RGB24;
        m_swsW = width;
        m_swsH = height;
        m_swsFmt = fmt;
    }

    sws_scale(m_swsCtx, frame->data, frame->linesize, 0, height,
              m_rgbFrame->data, m_rgbFrame->linesize);

    // 拷贝为 QImage（深拷贝，避免生命周期问题）
    QImage img(width, height, QImage::Format_RGB888);
    for (int y = 0; y < height; ++y) {
        memcpy(img.scanLine(y), m_rgbFrame->data[0] + y * m_rgbFrame->linesize[0],
               static_cast<size_t>(width) * 3);
    }
    return img;
}
