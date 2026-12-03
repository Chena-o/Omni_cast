#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QThread>
#include <QMutex>
#include <memory>

// gRPC 前向声明（scrcpy.pb.h / scrcpy.grpc.pb.h 由 proto 生成，全局命名空间）
namespace grpc {
class Channel;
class ClientContext;
class Status;
}  // namespace grpc

// 屏幕视频流接收：负责设备侧采集服务部署 + gRPC 连接 + 视频流接收。
// 已真机验证的部署链路：
//   1. push libscrcpy_server_*.so → /data/local/tmp/libscreen_casting.z.so
//   2. uitest start-daemon singleness --extension-name libscreen_casting.z.so -p 5000
//   3. fport tcp:5000 localabstract:scrcpy_grpc_socket
//   4. gRPC onStart → 流式接收 ReplyMessage.data（H.264）
class ScreenStream : public QObject {
    Q_OBJECT
public:
    explicit ScreenStream(QObject* parent = nullptr);
    ~ScreenStream() override;

    // 开始投屏：部署采集服务并建立 gRPC 连接，开始接收视频流
    bool start(const QString& serial, int localPort = 5000, bool wireless = false);
    void stop();

    bool isRunning() const;

    // 本地 server so 文件路径（随程序分发，默认程序目录下 server/ 内）
    void setServerSoPath(const QString& path);

signals:
    // 收到一段 H.264 码流
    void dataReady(const QByteArray& h264Data);
    void errorOccurred(const QString& message);
    // 视频流不可用（连接失败 / 服务端无帧输出）。
    // 典型场景：OpenHarmony 7.0 上旧版采集 so 的 CreateVirtualScreen ABI 不兼容，
    // 此时应切换到图片流兜底（ImageStream）。
    void videoFailed();
    void started();
    void stopped();

private:
    // 部署步骤（同步执行，返回是否成功）
    bool deploy(const QString& serial, int localPort, bool wireless = false);
    bool pushServer(const QString& serial);
    bool startDaemon(const QString& serial, int port, bool wireless = false);
    bool forwardPort(const QString& serial, int port);
    static void cleanup(const QString& serial, int port);

    // gRPC 接收循环（在独立线程运行）
    void runGrpcLoop(const QString& target, std::shared_ptr<std::atomic<bool>> runningCopy);

    // 执行一条 hdc 命令，返回输出
    static QString execHdc(const QString& args, int* exitCode = nullptr);

    QString m_serial;
    QString m_serverSoPath;
    int m_localPort = 5000;
    bool m_running = false;
    QThread* m_thread = nullptr;                      // gRPC 接收线程（joinable，防悬挂）
    QMutex m_ctxMutex;
    std::shared_ptr<grpc::ClientContext> m_ctx;
    std::shared_ptr<std::atomic<bool>> m_runningCopy;       // 由接收线程创建，stop() 用于 TryCancel
};
