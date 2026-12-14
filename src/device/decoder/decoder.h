#ifndef DECODER_H
#define DECODER_H
#include <QObject>

extern "C"
{
#include "libavcodec/avcodec.h"
#include "libavutil/hwcontext.h"
#include "libswscale/swscale.h"
}

#include <functional>

class VideoBuffer;
class Decoder : public QObject
{
    Q_OBJECT
public:
    Decoder(std::function<void(int width, int height, uint8_t* dataY, uint8_t* dataU, uint8_t* dataV, int linesizeY, int linesizeU, int linesizeV)> onFrame, QObject *parent = Q_NULLPTR);
    virtual ~Decoder();

    bool open();
    void close();
    bool push(const AVPacket *packet);
    void peekFrame(std::function<void(int width, int height, uint8_t* dataRGB32)> onFrame);

signals:
    void updateFPS(quint32 fps);

private slots:
    void onNewFrame();

signals:
    void newFrame();

private:
    void pushFrame();
    // 硬解：从候选像素格式中选 D3D11
    static enum AVPixelFormat getHwPixelFormat(AVCodecContext *ctx, const enum AVPixelFormat *pixFmts);
    // 硬解：GPU 帧 -> CPU YUV420P（保持现有 OpenGL 渲染路径不变）
    bool convertHardwareFrame(AVFrame *target);

private:
    VideoBuffer *m_vb = Q_NULLPTR;
    AVCodecContext *m_codecCtx = Q_NULLPTR;
    bool m_isCodecCtxOpen = false;
    std::function<void(int, int, uint8_t*, uint8_t*, uint8_t*, int, int, int)> m_onFrame = Q_NULLPTR;

    // 硬件解码(D3D11VA)
    bool m_hwDecoding = false;
    AVBufferRef *m_hwDeviceCtx = Q_NULLPTR;
    AVFrame *m_hwFrame = Q_NULLPTR;     // 硬解输出(D3D11 纹理)
    AVFrame *m_swFrame = Q_NULLPTR;     // 拷回内存的软件帧(通常 NV12)
    SwsContext *m_swsCtx = Q_NULLPTR;   // NV12 -> YUV420P
};

#endif // DECODER_H
