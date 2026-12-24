#include <QDebug>

#include "compat.h"
#include "decoder.h"
#include "videobuffer.h"

Decoder::Decoder(std::function<void(AVFrame *frame)> onFrame, QObject *parent)
    : QObject(parent)
    , m_vb(new VideoBuffer())
    , m_onFrame(onFrame)
{
    m_vb->init();
    connect(this, &Decoder::newFrame, this, &Decoder::onNewFrame, Qt::QueuedConnection);
    connect(m_vb, &VideoBuffer::updateFPS, this, &Decoder::updateFPS);
}

Decoder::~Decoder() {
    m_vb->deInit();
    delete m_vb;
}

bool Decoder::open()
{
    // 注意：FFmpeg 没有名为 h264_d3d11va 的独立解码器，
    // D3D11VA 是通过通用 "h264" 解码器 + hw_device_ctx + get_format 协商出来的。
    // 设置环境变量 QTSCRCPY_NO_HW_DECODE=1 可强制走软解，便于性能对比。
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!codec) {
        qCritical("H.264 decoder not found");
        return false;
    }

    const bool hwAllowed = qEnvironmentVariableIsEmpty("QTSCRCPY_NO_HW_DECODE");
    if (!hwAllowed) {
        qInfo("QTSCRCPY_NO_HW_DECODE is set, software decoding forced");
    } else {
        const int hwRc = av_hwdevice_ctx_create(&m_hwDeviceCtx, AV_HWDEVICE_TYPE_D3D11VA, Q_NULLPTR, Q_NULLPTR, 0);
        if (hwRc < 0) {
            char errbuf[AV_ERROR_MAX_STRING_SIZE] = { 0 };
            av_strerror(hwRc, errbuf, sizeof(errbuf) - 1);
            m_hwDeviceCtx = Q_NULLPTR;
            qWarning("D3D11VA device create failed (%s), fallback to software decoding", errbuf);
        }
    }
    m_hwDecoding = (m_hwDeviceCtx != Q_NULLPTR);

    // codec context
    m_codecCtx = avcodec_alloc_context3(codec);
    if (!m_codecCtx) {
        qCritical("Could not allocate decoder context");
        return false;
    }

    if (m_hwDecoding) {
        m_codecCtx->hw_device_ctx = av_buffer_ref(m_hwDeviceCtx);
        m_codecCtx->get_format = &Decoder::getHwPixelFormat;
        m_hwFrame = av_frame_alloc();
        m_swFrame = av_frame_alloc();
        if (!m_hwFrame || !m_swFrame) {
            qCritical("Could not allocate hardware frames");
            return false;
        }
    } else {
        // FFmpeg 默认 thread_count = 1（单线程软解），设为 0 让其按 CPU 核数自动多线程
        m_codecCtx->thread_count = 0;
    }

    if (avcodec_open2(m_codecCtx, codec, Q_NULLPTR) < 0) {
        qCritical("Could not open H.264 codec");
        return false;
    }
    m_isCodecCtxOpen = true;
    qInfo() << (m_hwDecoding ? "video decoder: h264 + D3D11VA (hardware)"
                             : "video decoder: h264 (software, multithread)");
    return true;
}

void Decoder::close()
{
    if (m_vb) {
        m_vb->interrupt();
    }

    if (m_hwFrame) {
        av_frame_free(&m_hwFrame);
    }
    if (m_swFrame) {
        av_frame_free(&m_swFrame);
    }
    if (m_swsCtx) {
        sws_freeContext(m_swsCtx);
        m_swsCtx = Q_NULLPTR;
    }
    if (m_hwDeviceCtx) {
        av_buffer_unref(&m_hwDeviceCtx);
    }

    if (!m_codecCtx) {
        return;
    }
    if (m_isCodecCtxOpen) {
        avcodec_close(m_codecCtx);
    }
    avcodec_free_context(&m_codecCtx);
}

enum AVPixelFormat Decoder::getHwPixelFormat(AVCodecContext *ctx, const enum AVPixelFormat *pixFmts)
{
    for (const enum AVPixelFormat *p = pixFmts; *p != AV_PIX_FMT_NONE; p++) {
        if (*p == AV_PIX_FMT_D3D11) {
            return *p;
        }
    }
    // 没有 D3D11 就用解码器默认格式（回退软解）
    return avcodec_default_get_format(ctx, pixFmts);
}

bool Decoder::convertHardwareFrame(AVFrame *target)
{
    if (!target || !m_swFrame || !m_hwFrame) {
        return false;
    }

    // 1) GPU 显存(D3D11 纹理) -> CPU 内存，输出通常是 NV12
    av_frame_unref(m_swFrame);
    int ret = av_hwframe_transfer_data(m_swFrame, m_hwFrame, 0);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = { 0 };
        av_strerror(ret, errbuf, sizeof(errbuf) - 1);
        qCritical("Could not transfer hardware frame to memory: %s", errbuf);
        return false;
    }

    const int width = m_swFrame->width;
    const int height = m_swFrame->height;

    // 2) 给渲染帧按需分配 YUV420P 缓冲（分辨率变化时重建）
    if (target->format != AV_PIX_FMT_YUV420P || target->width != width || target->height != height
        || !target->data[0]) {
        av_frame_unref(target);
        target->format = AV_PIX_FMT_YUV420P;
        target->width = width;
        target->height = height;
        const int rc = av_frame_get_buffer(target, 0);
        if (rc < 0) {
            qCritical("Could not allocate yuv420p frame buffer");
            return false;
        }
    }

    // 3) NV12 -> YUV420P，让后续 OpenGL 渲染路径完全不变
    m_swsCtx = sws_getCachedContext(m_swsCtx, width, height, static_cast<AVPixelFormat>(m_swFrame->format),
                                    width, height, AV_PIX_FMT_YUV420P,
                                    SWS_POINT, Q_NULLPTR, Q_NULLPTR, Q_NULLPTR);
    if (!m_swsCtx) {
        qCritical("Could not create sws context for hardware frame");
        return false;
    }
    sws_scale(m_swsCtx, m_swFrame->data, m_swFrame->linesize, 0, height, target->data, target->linesize);
    return true;
}

bool Decoder::push(const AVPacket *packet)
{
    if (!m_codecCtx || !m_vb) {
        return false;
    }
    AVFrame *decodingFrame = m_vb->decodingFrame();
#ifdef QTSCRCPY_LAVF_HAS_NEW_ENCODING_DECODING_API
    int ret = -1;
    if ((ret = avcodec_send_packet(m_codecCtx, packet)) < 0) {
        char errorbuf[255] = { 0 };
        av_strerror(ret, errorbuf, 254);
        qCritical("Could not send video packet: %s", errorbuf);
        return false;
    }
    if (m_hwDecoding) {
        // 硬解：先收到显存里的帧，再拷回内存转 YUV420P
        av_frame_unref(m_hwFrame);
        ret = avcodec_receive_frame(m_codecCtx, m_hwFrame);
    } else if (decodingFrame) {
        ret = avcodec_receive_frame(m_codecCtx, decodingFrame);
    }
    if (!ret) {
        if (m_hwDecoding && m_hwFrame->format == AV_PIX_FMT_D3D11) {
            // 真·硬解帧：GPU 显存 -> CPU YUV420P
            if (!convertHardwareFrame(decodingFrame)) {
                return false;
            }
        } else if (m_hwDecoding) {
            // 协商失败，get_format 回退成软件输出，直接转移到渲染帧
            av_frame_unref(decodingFrame);
            av_frame_move_ref(decodingFrame, m_hwFrame);
        }
        // a frame was received
        pushFrame();

        //emit getOneFrame(yuvDecoderFrame->data[0], yuvDecoderFrame->data[1], yuvDecoderFrame->data[2],
        //        yuvDecoderFrame->linesize[0], yuvDecoderFrame->linesize[1], yuvDecoderFrame->linesize[2]);

        /*
        // m_conver转换yuv为rgb是使用cpu转的，占用cpu太高，改用opengl渲染yuv
        // QImage的copy也非常占用内存，此方案不考虑
        if (!m_conver.isInit()) {
            qDebug() << "decoder frame format" << decodingFrame->format;
            m_conver.setSrcFrameInfo(codecCtx->width, codecCtx->height, AV_PIX_FMT_YUV420P);
            m_conver.setDstFrameInfo(codecCtx->width, codecCtx->height, AV_PIX_FMT_RGB32);
            m_conver.init();
        }
        if (!outBuffer) {
            outBuffer=new quint8[avpicture_get_size(AV_PIX_FMT_RGB32, codecCtx->width, codecCtx->height)];
            avpicture_fill((AVPicture *)rgbDecoderFrame, outBuffer, AV_PIX_FMT_RGB32, codecCtx->width, codecCtx->height);
        }
        m_conver.convert(decodingFrame, rgbDecoderFrame);
        //QImage tmpImg((uchar *)outBuffer, codecCtx->width, codecCtx->height, QImage::Format_RGB32);
        //QImage image = tmpImg.copy();
        //emit getOneImage(image);
        */
    } else if (ret != AVERROR(EAGAIN)) {
        qCritical("Could not receive video frame: %d", ret);
        return false;
    }
#else
    int gotPicture = 0;
    int len = -1;
    if (decodingFrame) {
        len = avcodec_decode_video2(m_codecCtx, decodingFrame, &gotPicture, packet);
    }
    if (len < 0) {
        qCritical("Could not decode video packet: %d", len);
        return false;
    }
    if (gotPicture) {
        pushFrame();
    }
#endif
    return true;
}

void Decoder::peekFrame(std::function<void (int, int, uint8_t *)> onFrame)
{
    if (!m_vb) {
        return;
    }
    m_vb->peekRenderedFrame(onFrame);
}

void Decoder::pushFrame()
{
    if (!m_vb) {
        return;
    }
    bool previousFrameSkipped = true;
    m_vb->offerDecodedFrame(previousFrameSkipped);
    if (previousFrameSkipped) {
        // the previous newFrame will consume this frame
        return;
    }
    emit newFrame();
}

void Decoder::onNewFrame() {
    if (!m_onFrame) {
        return;
    }

    AVFrame *retained = av_frame_alloc();
    if (!retained) {
        return;
    }

    m_vb->lock();
    const AVFrame *frame = m_vb->consumeRenderedFrame();
    const int refRc = av_frame_ref(retained, frame);
    m_vb->unLock();

    if (refRc < 0) {
        av_frame_free(&retained);
        return;
    }
    // 仅增加帧缓冲引用计数，不解码像素拷贝；解锁后解码线程可立即继续复用原 AVFrame，
    // 回调可在任意线程读取 retained 数据，用完由回调负责 av_frame_free。
    m_onFrame(retained);
}
