#include "ScreenStream.h"
#include "ProcessUtil.h"

#include <QProcess>
#include <QFileInfo>
#include <QThread>
#include <QCoreApplication>
#include <QFile>
#include <QElapsedTimer>
#include <atomic>
#include <thread>
#include <QMutex>

#include <grpcpp/grpcpp.h>
#include "scrcpy.grpc.pb.h"

ScreenStream::ScreenStream(QObject* parent) : QObject(parent) {
    // 默认 server so 路径：程序目录下 server/ 内
    m_serverSoPath = QCoreApplication::applicationDirPath()
                     + "/server/libscrcpy_server_unix_6.4.z.so";
}

ScreenStream::~ScreenStream() {
    stop();
}

void ScreenStream::setServerSoPath(const QString& path) {
    m_serverSoPath = path;
}

bool ScreenStream::isRunning() const {
    return m_running;
}

QString ScreenStream::execHdc(const QString& args, int* exitCode) {
    QProcess p;
    silenceConsole(&p);
    trackProcess(&p);
    QElapsedTimer t;
    t.start();
    p.start("hdc", QProcess::splitCommand(args));
    const bool ok = p.waitForFinished(10000);
    untrackProcess(&p);
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    const QString err = QString::fromUtf8(p.readAllStandardError());
    if (exitCode) {
        *exitCode = p.exitCode();
    }
    // 调试日志
    QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
    if (f.open(QIODevice::Append)) {
        f.write(QString("[%1ms] wait=%2 exit=%3\n  CMD: %4\n  OUT: %5\n  ERR: %6\n")
                    .arg(t.elapsed()).arg(ok).arg(p.exitCode())
                    .arg(args, out, err).toUtf8());
        f.close();
    }
    return out + err;
}

bool ScreenStream::start(const QString& serial, int localPort, bool wireless) {
    {
        QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
        if (f.open(QIODevice::Append)) {
            f.write(QString("STREAM: start running=%1\n").arg(m_running).toUtf8());
            f.close();
        }
    }
    if (m_running) {
        stop();
    }
    m_serial = serial;
    m_localPort = localPort;

    // 1. 部署设备侧采集服务
    if (!deploy(serial, localPort, wireless)) {
        return false;
    }

    // 2. 启动 gRPC 接收线程
    m_running = true;
    const QString target = QString("127.0.0.1:%1").arg(localPort);
    m_runningCopy = std::make_shared<std::atomic<bool>>(true);
    m_thread = QThread::create([this, target]() { runGrpcLoop(target, m_runningCopy); });
    m_thread->start();

    emit started();
    return true;
}

void ScreenStream::stop() {
    m_running = false;
    if (m_runningCopy) m_runningCopy->store(false);   // 让看门狗立刻退出
    {
        QMutexLocker l(&m_ctxMutex);
        if (m_ctx) m_ctx->TryCancel();   // 打断阻塞中的 gRPC Read，让接收线程立刻退出
    }
    killActiveProcess();
    // cleanup 里的 hdc 命令可能耗时数秒，放到后台线程执行，避免阻塞 GUI
    const QString serial = m_serial;
    const int port = m_localPort;
    std::thread([serial, port]() { cleanup(serial, port); }).detach();
    if (m_thread) {
        if (m_thread->wait(3000)) {
            delete m_thread;
        } else {
            connect(m_thread, &QThread::finished, m_thread, &QThread::deleteLater);
        }
        m_thread = nullptr;
    }
    emit stopped();
}

// ---------------------------------------------------------------- 部署
bool ScreenStream::deploy(const QString& serial, int localPort, bool wireless) {
    if (!pushServer(serial)) {
        emit errorOccurred(QStringLiteral("推送采集服务失败"));
        return false;
    }
    if (!startDaemon(serial, localPort, wireless)) {
        emit errorOccurred(QStringLiteral("启动采集服务失败"));
        return false;
    }
    // 等待 daemon 初始化 gRPC 服务
    QThread::msleep(2000);
    if (!forwardPort(serial, localPort)) {
        emit errorOccurred(QStringLiteral("端口转发失败"));
        return false;
    }
    // 唤醒屏幕（投屏需要屏幕亮起 + 画面变动才会推流）
    execHdc(QString("-t %1 shell power-shell wakeup").arg(serial));
    return true;
}

bool ScreenStream::pushServer(const QString& serial) {
    const QFileInfo fi(m_serverSoPath);
    if (!fi.exists()) {
        emit errorOccurred(QStringLiteral("找不到 server so：%1").arg(m_serverSoPath));
        return false;
    }

    // push 到 /data/local/tmp/（file send 会保留本地相对路径，故先 cd 到文件目录）
    QProcess p;
    silenceConsole(&p);
    p.setWorkingDirectory(fi.absolutePath());
    p.start("hdc", QStringList() << "-t" << serial << "file send"
                                  << fi.fileName() << "/data/local/tmp/");
    p.waitForFinished(15000);

    // 重命名为 libscreen_casting.z.so
    const QString remotePath = QString("/data/local/tmp/%1").arg(fi.fileName());
    const QString mvCmd = QString("mv %1 /data/local/tmp/libscreen_casting.z.so")
                              .arg(remotePath);
    execHdc(QString("-t %1 shell \"%2\"").arg(serial, mvCmd));
    return true;
}

bool ScreenStream::startDaemon(const QString& serial, int port, bool wireless) {
    // 参数与 HOScrcpy SDK（HosRemoteConfig.getParams）对齐：
    //   -scale 1 -frameRate 60 -bitRate <bps> -p <port> -iFrameInterval 2000
    // 无线场景降码率/帧率，避免 Wi-Fi 带宽不足导致卡顿
    const int fps = wireless ? 30 : 60;
    const int bitRate = wireless ? 3145728 : 8388608;   // 3Mbps / 8Mbps
    const QString cmd = QString(
        "/system/bin/uitest start-daemon singleness "
        "--extension-name libscreen_casting.z.so "
        "-scale 1 -frameRate %1 -bitRate %2 -p %3 -iFrameInterval 2000 "
        "> /dev/null 2>&1 &").arg(fps).arg(bitRate).arg(port);
    execHdc(QString("-t %1 shell \"%2\"").arg(serial, cmd));
    return true;
}

bool ScreenStream::forwardPort(const QString& serial, int port) {
    // 先删旧规则再重建：hdc server 重启后残留的 fport 规则可能失效
    // （表现为 TCP 连接被拒绝），重建可恢复。
    execHdc(QString("-t %1 fport rm tcp:%2 localabstract:scrcpy_grpc_socket")
                .arg(serial).arg(port));
    const QString out = execHdc(QString("-t %1 fport tcp:%2 localabstract:scrcpy_grpc_socket")
                                    .arg(serial).arg(port));
    return out.contains("OK");
}

void ScreenStream::cleanup(const QString& serial, int port) {
    if (serial.isEmpty()) {
        return;
    }
    execHdc(QString("-t %1 fport rm tcp:%2 localabstract:scrcpy_grpc_socket")
                .arg(serial).arg(port));
    // 停止 daemon（找到 uitest 进程并 kill）
    execHdc(QString("-t %1 shell \"pidof uitest | xargs kill -9\"")
                .arg(serial));
}

// ---------------------------------------------------------------- gRPC
void ScreenStream::runGrpcLoop(const QString& target, std::shared_ptr<std::atomic<bool>> runningCopy) {
    auto log = [](const QString& msg) {
        QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
        if (f.open(QIODevice::Append)) {
            f.write(("GPRC: " + msg + "\n").toUtf8());
            f.close();
        }
    };
    log("线程已启动 target=" + target);

    // channel 为线程局部变量，避免与 stop() 竞态
    const auto channel = grpc::CreateChannel(target.toStdString(),
                                             grpc::InsecureChannelCredentials());

    // 等待通道就绪（设备侧服务可能刚启动）
    const auto deadline = std::chrono::system_clock::now() + std::chrono::seconds(10);
    bool connected = false;
    while (!(connected = channel->WaitForConnected(deadline)) && m_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    log(QString("target=%1 connected=%2 running=%3").arg(target).arg(connected).arg(m_running));
    if (!m_running) {
        return;
    }
    if (!connected) {
        emit videoFailed();
        return;
    }

    auto stub = ScrcpyService::NewStub(channel);
    auto context = std::make_shared<grpc::ClientContext>();
    {
        QMutexLocker l(&m_ctxMutex);
        m_ctx = context;
    }
    Empty request;
    std::unique_ptr<grpc::ClientReader<ScreenReply>> reader =
        stub->onStart(context.get(), request);
    log("onStart 已调用");

    // 看门狗：1 秒无帧则请求关键帧；8 秒仍无帧判定视频流不可用
    // （OpenHarmony 7.0 上旧版 so 的 CreateVirtualScreen 失败时，流会静默挂起或立即结束）
    auto frameCount = std::make_shared<std::atomic<int>>(0);
    // 看门狗线程只捕获堆上副本（running/ctx/frameCount），不引用 this 与栈变量，
    // 避免对象析构后悬挂访问（此前 detached 捕获 [&] 是崩溃源）
    auto* stubRaw = stub.get();
    std::thread watchdog([runningCopy, context, stubRaw, frameCount, log]() {
        for (int i = 0; i < 80 && runningCopy->load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (frameCount->load() > 0) {
                return;
            }
            if (i == 10) {
                grpc::ClientContext idrCtx;
                idrCtx.set_deadline(std::chrono::system_clock::now()
                                    + std::chrono::seconds(2));
                ReplyEndMessage idrReply;
                stubRaw->onRequestIDRFrame(&idrCtx, Empty{}, &idrReply);
            }
        }
        if (runningCopy->load() && frameCount->load() == 0) {
            log("8 秒无帧，取消视频流");
            context->TryCancel();
        }
    });
    
    ScreenReply reply;
    while (runningCopy->load() && reader->Read(&reply)) {
        // 视频数据在 payload["data"].val_bytes 中（与 HOScrcpy SDK 一致）；
        // 兼容个别版本直接放在 data 字段的情况。
        std::string video;
        const auto it = reply.payload().find("data");
        if (it != reply.payload().end() && it->second.values_case() == ParamValue::kValBytes) {
            video = it->second.val_bytes();
        } else if (!reply.data().empty()) {
            video = reply.data();
        }
        if (!video.empty()) {
            frameCount->fetch_add(1);
            const QByteArray h264(video.data(), static_cast<int>(video.size()));
            emit dataReady(h264);
        }
    }
    const int frames = frameCount->load();
    log(QString("流结束 frameCount=%1").arg(frames));

    const grpc::Status status = reader->Finish();
    if (watchdog.joinable()) watchdog.join();
    // 先读运行标志再清除——videoFailed（→图片兜底）必须在标志有效时发出
    const bool wasRunning = runningCopy->load();
    runningCopy->store(false);
    {
        QMutexLocker l(&m_ctxMutex);
        m_ctx.reset();
    }

    if (wasRunning && frames == 0) {
        // 服务端一帧都没输出 → 视频流不可用，交给图片流兜底
        emit videoFailed();
    } else if (wasRunning) {
        emit errorOccurred(QStringLiteral("视频流结束：%1")
                               .arg(QString::fromStdString(status.error_message())));
    }
}
