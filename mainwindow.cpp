#include "mainwindow.h"

#include <algorithm>

#include <QApplication>
#include <QDebug>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeData>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QUrl>

static const QString BASE_WINDOW_TITLE = "PC카톡용 동영상 인코더";

static QString formatDuration(qint64 sec) {
    if (sec < 0) sec = 0;
    qint64 h = sec / 3600;
    qint64 m = (sec % 3600) / 60;
    qint64 s = sec % 60;

    if (h > 0) {
        return QString("%1시간 %2분 %3초").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    }
    if (m > 0) {
        return QString("%1분 %2초").arg(m).arg(s, 2, 10, QChar('0'));
    }
    return QString("%1초").arg(s);
}

QString MainWindow::findFfmpegPath() const {
    QString ffmpegName =
#ifdef Q_OS_WIN
        "ffmpeg.exe";
#else
        "ffmpeg";
#endif
    QString localPath = QDir(QCoreApplication::applicationDirPath()).filePath(ffmpegName);
    if (QFileInfo::exists(localPath)) {
        return localPath;
    }

    return QStandardPaths::findExecutable("ffmpeg");
}

QString MainWindow::configFilePath() const {
    return QDir(QCoreApplication::applicationDirPath()).filePath("config.ini");
}

void MainWindow::setInputFile(const QString &filePath, bool overwriteOutput) {
    inputEdit->setText(filePath);
    if (overwriteOutput || outputEdit->text().trimmed().isEmpty()) {
        QFileInfo fi(filePath);
        QString defaultOutputPath = fi.dir().filePath(fi.completeBaseName() + "_encoded.mp4");
        outputEdit->setText(defaultOutputPath);
    }
}

void MainWindow::setEncodingUiState(bool isEncoding) {
    inputEdit->setEnabled(!isEncoding);
    inputBrowseBtn->setEnabled(!isEncoding);
    outputEdit->setEnabled(!isEncoding);
    outputBrowseBtn->setEnabled(!isEncoding);
    radio_hevc->setEnabled(!isEncoding);
    radio_av1->setEnabled(!isEncoding);
    accelCombo->setEnabled(!isEncoding);
    refreshAccelBtn->setEnabled(!isEncoding && !m_isDetecting);
    startButton->setEnabled(!isEncoding && !m_isDetecting && accelCombo->count() > 0);
    cancelButton->setEnabled(isEncoding);
}

double MainWindow::getVideoDuration(const QString &ffmpegPath, const QString &inputPath) {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QProcess probeProcess;
    probeProcess.start(ffmpegPath, QStringList() << "-nostdin" << "-i" << inputPath);
    probeProcess.waitForFinished(5000);
    QApplication::restoreOverrideCursor();

    QString output = QString::fromUtf8(probeProcess.readAllStandardError());
    static QRegularExpression rx(R"(Duration:\s*(\d+):(\d+):(\d+(?:\.\d+)?))");
    auto match = rx.match(output);
    if (match.hasMatch()) {
        int hours = match.captured(1).toInt();
        int mins = match.captured(2).toInt();
        double secs = match.captured(3).toDouble();
        return hours * 3600.0 + mins * 60.0 + secs;
    }
    return 0.0;
}

bool MainWindow::testEncoder(const QString &ffmpegPath, const QString &encoderName) {
    QProcess process;
    QStringList args;
    args << "-nostdin"
         << "-f" << "lavfi"
         << "-i" << "color=c=black:s=256x256"
         << "-frames:v" << "1"
         << "-pix_fmt" << "yuv420p"
         << "-c:v" << encoderName
         << "-f" << "null"
         << "-";

    process.start(ffmpegPath, args);
    if (!process.waitForStarted(1000)) {
        return false;
    }

    for (int i = 0; i < 35; ++i) {
        if (QThread::currentThread()->isInterruptionRequested()) {
            process.kill();
            process.waitForFinished(500);
            return false;
        }
        if (process.waitForFinished(100)) {
            break;
        }
    }

    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(500);
        qDebug() << "[인코더 시간 초과(Timeout)]" << encoderName;
        return false;
    }

    bool success = (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0);
    if (!success) {
        qDebug() << "[인코더 테스트 실패]" << encoderName << ":" << process.readAllStandardError();
    }
    return success;
}

void MainWindow::detectSupportedEncoders(bool forceRefresh) {
    if (m_isDetecting) return;

    QString ffmpegPath = findFfmpegPath();
    if (ffmpegPath.isEmpty()) {
        accelCombo->clear();
        accelCombo->addItem("FFmpeg 없음");
        statusLabel->setText("FFmpeg를 찾을 수 없습니다.");
        startButton->setEnabled(false);
        QMessageBox::critical(this, "오류", "실행 폴더 또는 시스템 경로에서 FFmpeg를 찾을 수 없습니다.\nffmpeg 실행 파일을 프로그램과 같은 폴더에 넣어 주세요.");
        return;
    }

    QString iniPath = configFilePath();
    QSettings settings(iniPath, QSettings::IniFormat);

    if (!forceRefresh) {
        QStringList cached = settings.value("Hardware/supportedEncoders").toStringList();
        if (!cached.isEmpty()) {
            m_supportedEncoders = QSet<QString>(cached.begin(), cached.end());
            updateAccelCombo();
            statusLabel->setText(accelCombo->count() > 0 ? "대기 중" : "사용 가능한 인코더 없음");
            qDebug() << "캐시된 하드웨어 가속 정보를 불러왔습니다:" << cached;
            return;
        }
    }

    m_isDetecting = true;
    radio_hevc->setEnabled(false);
    radio_av1->setEnabled(false);
    accelCombo->clear();
    accelCombo->addItem("하드웨어 가속 확인 중...");
    accelCombo->setEnabled(false);
    refreshAccelBtn->setEnabled(false);
    startButton->setEnabled(false);
    statusLabel->setText("시스템 하드웨어 가속 장치를 확인하고 있습니다...");

    m_detectThread = QThread::create([this, ffmpegPath, iniPath]() {
        QStringList candidates = {
            "libx265", "hevc_nvenc", "hevc_qsv", "hevc_amf",
            "libsvtav1", "av1_nvenc", "av1_qsv", "av1_amf"
        };

        QSet<QString> detected;
        for (const QString &enc : candidates) {
            if (testEncoder(ffmpegPath, enc)) {
                detected.insert(enc);
                qDebug() << "[하드웨어 가속 감지 성공]:" << enc;
            }
        }

        if (QThread::currentThread()->isInterruptionRequested()) {
            return;
        }

        QMetaObject::invokeMethod(this, [this, detected, iniPath]() {
            m_supportedEncoders = detected;
            m_isDetecting = false;

            if (!detected.isEmpty()) {
                QSettings settings(iniPath, QSettings::IniFormat);
                settings.setValue("Hardware/supportedEncoders", QStringList(detected.begin(), detected.end()));
                settings.sync();
            }

            radio_hevc->setEnabled(true);
            radio_av1->setEnabled(true);
            accelCombo->setEnabled(true);
            refreshAccelBtn->setEnabled(true);
            updateAccelCombo();
            statusLabel->setText(accelCombo->count() > 0 ? "대기 중" : "사용 가능한 인코더 없음");
        }, Qt::QueuedConnection);
    });

    connect(m_detectThread, &QThread::finished, this, [this]() {
        if (m_detectThread) {
            m_detectThread->deleteLater();
            m_detectThread = nullptr;
        }
    });
    m_detectThread->start();
}

void MainWindow::updateAccelCombo() {
    QSignalBlocker blocker(accelCombo);

    accelCombo->clear();

    if (group->checkedId() == 0) {
        if (m_supportedEncoders.contains("libx265"))
            accelCombo->addItem("CPU (소프트웨어)", "libx265");
        if (m_supportedEncoders.contains("hevc_nvenc"))
            accelCombo->addItem("GPU: NVIDIA (NVENC)", "hevc_nvenc");
        if (m_supportedEncoders.contains("hevc_qsv"))
            accelCombo->addItem("GPU: Intel (QuickSync)", "hevc_qsv");
        if (m_supportedEncoders.contains("hevc_amf"))
            accelCombo->addItem("GPU: AMD (AMF)", "hevc_amf");
    } else { // AV1
        if (m_supportedEncoders.contains("libsvtav1"))
            accelCombo->addItem("CPU (소프트웨어)", "libsvtav1");
        if (m_supportedEncoders.contains("av1_nvenc"))
            accelCombo->addItem("GPU: NVIDIA (NVENC)", "av1_nvenc");
        if (m_supportedEncoders.contains("av1_qsv"))
            accelCombo->addItem("GPU: Intel (QuickSync)", "av1_qsv");
        if (m_supportedEncoders.contains("av1_amf"))
            accelCombo->addItem("GPU: AMD (AMF)", "av1_amf");
    }

    QSettings settings(configFilePath(), QSettings::IniFormat);
    QString key = (group->checkedId() == 0) ? "Codec/lastHevcAccel" : "Codec/lastAv1Accel";
    QString savedAccel = settings.value(key).toString();

    int targetIndex = accelCombo->findData(savedAccel);
    if (targetIndex >= 0) {
        accelCombo->setCurrentIndex(targetIndex);
    } else {
        // 저장된 값이 없으면 GPU 가속 우선 선택
        for (int i = 0; i < accelCombo->count(); ++i) {
            QString codec = accelCombo->itemData(i).toString();
            if (codec != "libx265" && codec != "libsvtav1") {
                accelCombo->setCurrentIndex(i);
                break;
            }
        }
    }

    if (!m_isDetecting && !m_process) {
        startButton->setEnabled(accelCombo->count() > 0);
    }
}

void MainWindow::startEncoding(const QString &inputPath, const QString &outputPath) {
    if (m_process || m_isDetecting) return;

    QString trimmedInputPath = inputPath.trimmed();
    QFileInfo inputFi(trimmedInputPath);
    if (trimmedInputPath.isEmpty() || !inputFi.exists() || !inputFi.isFile()) {
        QMessageBox::warning(this, "경고", "입력 영상 파일이 올바르지 않습니다.");
        return;
    }

    QString trimmedOutputPath = outputPath.trimmed();
    if (trimmedOutputPath.isEmpty()) {
        QMessageBox::warning(this, "경고", "출력 파일 경로를 지정해 주세요.");
        return;
    }

    if (QFileInfo(trimmedOutputPath).suffix().isEmpty()) {
        trimmedOutputPath += ".mp4";
        outputEdit->setText(trimmedOutputPath);
    }

    if (QFileInfo(trimmedInputPath).absoluteFilePath() == QFileInfo(trimmedOutputPath).absoluteFilePath()) {
        QMessageBox::warning(this, "경고", "입력 파일과 출력 파일 경로가 같을 수 없습니다.");
        return;
    }

    if (!QFileInfo(trimmedOutputPath).dir().exists()) {
        QMessageBox::warning(this, "경고", "출력 파일을 저장할 폴더가 존재하지 않습니다.");
        return;
    }

    if (QFileInfo::exists(trimmedOutputPath)) {
        auto reply = QMessageBox::question(
            this,
            "덮어쓰기 확인",
            "출력 경로에 동일한 이름의 파일이 이미 존재합니다.\n덮어쓰시겠습니까?",
            QMessageBox::Yes | QMessageBox::No
            );
        if (reply != QMessageBox::Yes) {
            return;
        }
    }

    QString ffmpegPath = findFfmpegPath();
    if (ffmpegPath.isEmpty()) {
        QMessageBox::critical(this, "오류", "FFmpeg 실행 파일을 찾을 수 없습니다.");
        return;
    }

    double durationSec = getVideoDuration(ffmpegPath, trimmedInputPath);
    if (durationSec <= 0.0) {
        QMessageBox::warning(this, "오류", "영상 길이를 읽어올 수 없습니다. 올바른 비디오 파일인지 확인하세요.");
        return;
    }
    m_totalDurationUs = static_cast<qint64>(durationSec * 1000000.0);

    const double TARGET_SIZE_MB = 290.0;
    const double TARGET_BITS = TARGET_SIZE_MB * 1024.0 * 1024.0 * 8.0;

    int audioBitrateKbps = 128;
    if (durationSec > 10800.0) {
        audioBitrateKbps = 64;
    }

    double totalBitrateBps = TARGET_BITS / durationSec;
    double videoBitrateBps = totalBitrateBps - (audioBitrateKbps * 1000.0);
    int videoBitrateKbps = static_cast<int>(videoBitrateBps / 1000.0);
    videoBitrateKbps = std::clamp(videoBitrateKbps, 150, 8000);

    double estTotalMB = ((videoBitrateKbps + audioBitrateKbps) * 1000.0 * durationSec) / (8.0 * 1024.0 * 1024.0);
    if (estTotalMB > 295.0) {
        auto reply = QMessageBox::warning(
            this,
            "용량 초과 경고",
            QString("영상이 너무 길어 최소 화질로 인코딩해도 예상 용량(약 %1 MB)이 카카오톡 제한(300 MB)을 초과할 수 있습니다.\n계속 진행하시겠습니까?")
                .arg(estTotalMB, 0, 'f', 1),
            QMessageBox::Yes | QMessageBox::No
            );
        if (reply != QMessageBox::Yes) {
            return;
        }
    }

    int maxRateKbps = static_cast<int>(videoBitrateKbps * 1.15);
    int bufSizeKbps = videoBitrateKbps * 2;

    qDebug() << "영상 길이:" << durationSec << "초 | 계산된 비디오 비트레이트:" << videoBitrateKbps << "kbps";

    QString videoCodec = accelCombo->currentData().toString();
    if (videoCodec.isEmpty()) {
        QMessageBox::critical(this, "오류", "사용 가능한 인코더가 선택되지 않았습니다.");
        return;
    }

    m_isCancelled = false;
    m_lastErrorLog.clear();
    m_currentOutputPath = trimmedOutputPath;
    progressBar->setValue(0);
    statusLabel->setText(QString("인코딩 준비 중... (비디오: %1 kbps)").arg(videoBitrateKbps));
    setWindowTitle(QString("[0%] %1").arg(BASE_WINDOW_TITLE));

    setEncodingUiState(true);

    m_process = new QProcess(this);

    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        qDebug() << "프로세스 실행 에러: " << error;
        if (error == QProcess::FailedToStart && m_process) {
            m_process->deleteLater();
            m_process = nullptr;
            m_currentOutputPath.clear();
            setEncodingUiState(false);
            progressBar->setValue(0);
            statusLabel->setText("FFmpeg 실행 실패");
            setWindowTitle(BASE_WINDOW_TITLE);
            QMessageBox::critical(this, "오류", "FFmpeg 프로세스를 시작할 수 없습니다.");
        }
    });

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        while (m_process->canReadLine()) {
            QString line = QString::fromUtf8(m_process->readLine()).trimmed();
            if (line.startsWith("out_time_us=")) {
                bool ok = false;
                qint64 currentUs = line.mid(12).toLongLong(&ok);
                if (ok && m_totalDurationUs > 0) {
                    double ratio = qBound(0.0, static_cast<double>(currentUs) / m_totalDurationUs, 1.0);
                    int percent = qBound(0, static_cast<int>(ratio * 100.0), 100);
                    progressBar->setValue(percent);
                    setWindowTitle(QString("[%1%] %2").arg(percent).arg(BASE_WINDOW_TITLE));

                    qint64 elapsedMs = m_timer.elapsed();
                    if (elapsedMs > 1000 && ratio > 0.01) {
                        qint64 totalEstMs = static_cast<qint64>(elapsedMs / ratio);
                        qint64 remainingSec = (totalEstMs - elapsedMs) / 1000;
                        statusLabel->setText(QString("남은 시간: 약 %1").arg(formatDuration(remainingSec)));
                    } else {
                        statusLabel->setText("남은 시간 계산 중...");
                    }
                }
            } else if (line == "progress=end") {
                progressBar->setValue(100);
                setWindowTitle(QString("[100%] %1").arg(BASE_WINDOW_TITLE));
                statusLabel->setText("마무리 작업 중...");
            }
        }
    });

    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        QString errOutput = QString::fromUtf8(m_process->readAllStandardError());
        m_lastErrorLog += errOutput;
        if (m_lastErrorLog.length() > 2000) {
            m_lastErrorLog = m_lastErrorLog.right(2000);
        }
    });

    connect(m_process, &QProcess::finished, this, [this, trimmedOutputPath](int exitCode, QProcess::ExitStatus exitStatus) {
        setWindowTitle(BASE_WINDOW_TITLE);

        if (m_isCancelled) {
            progressBar->setValue(0);
            statusLabel->setText("인코딩 취소됨");
            qDebug() << "인코딩이 사용자에 의해 중단되었습니다.";
            QMessageBox::warning(this, "취소됨", "인코딩이 중단되었습니다.");

            if (QFile::exists(trimmedOutputPath)) {
                QFile::remove(trimmedOutputPath);
            }
        } else if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            progressBar->setValue(100);
            qint64 totalSec = m_timer.elapsed() / 1000;

            QFileInfo outFi(trimmedOutputPath);
            double sizeInMiB = outFi.size() / (1024.0 * 1024.0);

            statusLabel->setText(QString("완료! (%1 MiB, 소요 시간: %2)").arg(sizeInMiB, 0, 'f', 1).arg(formatDuration(totalSec)));
            qDebug() << "인코딩 성공!";
            QMessageBox::information(this, "완료", QString("인코딩이 완료되었습니다.\n용량: %1 MiB\n소요 시간: %2")
                                                       .arg(sizeInMiB, 0, 'f', 1).arg(formatDuration(totalSec)));
        } else {
            progressBar->setValue(0);
            statusLabel->setText("인코딩 실패");
            qDebug() << "인코딩 실패 또는 강제 종료";

            QString errorMsg = "인코딩 중 오류가 발생했습니다.";
            QString currentCodec = accelCombo->currentData().toString();
            if (currentCodec != "libx265" && currentCodec != "libsvtav1") {
                errorMsg += QString("\n\n팁: 현재 그래픽카드가 [%1] 가속을 지원하지 않거나 드라이버가 구버전일 수 있습니다. 'CPU (소프트웨어)'로 변경 후 다시 시도해 보세요.")
                                .arg(accelCombo->currentText());
            }

            QMessageBox msgBox(this);
            msgBox.setIcon(QMessageBox::Critical);
            msgBox.setWindowTitle("오류");
            msgBox.setText(errorMsg);
            if (!m_lastErrorLog.isEmpty()) {
                msgBox.setDetailedText(m_lastErrorLog);
            }
            msgBox.exec();

            qDebug() << "FFmpeg 에러 상세:" << m_lastErrorLog;
        }

        m_process->deleteLater();
        m_process = nullptr;
        m_currentOutputPath.clear();
        setEncodingUiState(false);
    });

    QString scaleFilter = "scale='if(gte(iw,ih),min(1920,iw),min(1080,iw))':'if(gte(iw,ih),min(1080,ih),min(1920,ih))':force_original_aspect_ratio=decrease:force_divisible_by=2";

    QStringList args;
    args << "-nostdin"
         << "-y"
         << "-i" << inputPath
         << "-map" << "0:v:0"
         << "-map" << "0:a:0?"
         << "-c:v" << videoCodec
         << "-b:v" << QString("%1k").arg(videoBitrateKbps)
         << "-maxrate" << QString("%1k").arg(maxRateKbps)
         << "-bufsize" << QString("%1k").arg(bufSizeKbps)
         << "-pix_fmt" << "yuv420p"
         << "-vf" << scaleFilter
         << "-c:a" << "aac"
         << "-ac" << "2"
         << "-b:a" << QString("%1k").arg(audioBitrateKbps);

    if (trimmedOutputPath.endsWith(".mp4", Qt::CaseInsensitive)) {
        if (videoCodec.contains("hevc") || videoCodec == "libx265") {
            args << "-tag:v" << "hvc1";
        }
        args << "-movflags" << "+faststart";
    }

    args << "-progress" << "pipe:1"
         << trimmedOutputPath;

    m_timer.start();
    m_process->start(ffmpegPath, args);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    auto *central = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(central);

    auto *inputLayout = new QHBoxLayout();
    inputEdit = new QLineEdit(central);
    inputEdit->setPlaceholderText("입력 영상 파일을 선택하세요...");
    inputBrowseBtn = new QPushButton("입력 파일...", central);
    inputLayout->addWidget(inputEdit);
    inputLayout->addWidget(inputBrowseBtn);

    auto *outputLayout = new QHBoxLayout();
    outputEdit = new QLineEdit(central);
    outputEdit->setPlaceholderText("출력 파일 경로...");
    outputBrowseBtn = new QPushButton("저장 위치...", central);
    outputLayout->addWidget(outputEdit);
    outputLayout->addWidget(outputBrowseBtn);

    auto *codecGroup = new QGroupBox("코덱 설정", central);
    auto *codecLayout = new QHBoxLayout(codecGroup);
    radio_hevc = new QRadioButton("HEVC", central);
    radio_av1 = new QRadioButton("AV1", central);
    radio_hevc->setChecked(true);

    group = new QButtonGroup(this);
    group->addButton(radio_hevc, 0);
    group->addButton(radio_av1, 1);

    accelCombo = new QComboBox(central);

    refreshAccelBtn = new QPushButton("새로고침", central);
    refreshAccelBtn->setToolTip("그래픽카드 가속 지원 여부를 다시 검사합니다.");

    codecLayout->addWidget(radio_hevc);
    codecLayout->addWidget(radio_av1);
    codecLayout->addSpacing(15);
    codecLayout->addWidget(new QLabel("가속 장치:", central));
    codecLayout->addWidget(accelCombo);
    codecLayout->addWidget(refreshAccelBtn);
    codecLayout->addStretch();

    progressBar = new QProgressBar(central);
    progressBar->setRange(0, 100);
    progressBar->setValue(0);
    progressBar->setTextVisible(true);

    statusLabel = new QLabel("대기 중", central);
    statusLabel->setAlignment(Qt::AlignCenter);

    auto *btnLayout = new QHBoxLayout();
    startButton = new QPushButton("인코딩 시작", central);
    cancelButton = new QPushButton("강제 종료", central);
    cancelButton->setEnabled(false);

    btnLayout->addWidget(startButton);
    btnLayout->addWidget(cancelButton);

    mainLayout->addLayout(inputLayout);
    mainLayout->addLayout(outputLayout);
    mainLayout->addWidget(codecGroup);
    mainLayout->addWidget(progressBar);
    mainLayout->addWidget(statusLabel);
    mainLayout->addLayout(btnLayout);

    setCentralWidget(central);

    setWindowTitle(BASE_WINDOW_TITLE);
    resize(500, 250);
    setAcceptDrops(true);

    QSettings settings(configFilePath(), QSettings::IniFormat);
    int savedCodecId = settings.value("Codec/lastCodec", 0).toInt();
    if (savedCodecId == 1) {
        radio_av1->setChecked(true);
    } else {
        radio_hevc->setChecked(true);
    }

    detectSupportedEncoders();

    connect(refreshAccelBtn, &QPushButton::clicked, this, [this]() {
        detectSupportedEncoders(true);
    });

    connect(group, &QButtonGroup::idToggled, this, [this](int id, bool checked) {
        if (checked) {
            QSettings settings(configFilePath(), QSettings::IniFormat);
            settings.setValue("Codec/lastCodec", id);
            if (!m_isDetecting) {
                updateAccelCombo();
            }
        }
    });

    connect(accelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0 || m_isDetecting) return;
        QString codecData = accelCombo->itemData(index).toString();
        if (!codecData.isEmpty()) {
            QSettings settings(configFilePath(), QSettings::IniFormat);
            QString key = (group->checkedId() == 0) ? "Codec/lastHevcAccel" : "Codec/lastAv1Accel";
            settings.setValue(key, codecData);
        }
    });

    connect(inputEdit, &QLineEdit::editingFinished, this, [this]() {
        QString path = inputEdit->text().trimmed();
        if (!path.isEmpty() && QFileInfo(path).isFile()) {
            setInputFile(path, false);
        }
    });

    connect(inputBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString startDir = inputEdit->text().isEmpty() ? QDir::homePath() : inputEdit->text();

        QString selectedFile = QFileDialog::getOpenFileName(
            this,
            "입력 영상 선택",
            startDir,
            "비디오 파일 (*.mp4 *.mkv *.avi *.mov *.wmv *.flv);;모든 파일 (*.*)"
        );

        if (!selectedFile.isEmpty()) {
            setInputFile(selectedFile);
        }
    });

    connect(outputBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString startPath = outputEdit->text().trimmed();
        if (startPath.isEmpty()) {
            startPath = inputEdit->text().isEmpty()
                            ? QDir::homePath()
                            : QFileInfo(inputEdit->text()).absolutePath();
        }

        QString saveFile = QFileDialog::getSaveFileName(
            this,
            "출력 영상 지정 위치",
            startPath,
            "MP4 파일 (*.mp4);;MKV 파일 (*.mkv);;모든 파일 (*.*)"
        );

        if (!saveFile.isEmpty()) {
            outputEdit->setText(saveFile);
        }
    });

    connect(startButton, &QPushButton::clicked, this, [this]() {
        startEncoding(inputEdit->text(), outputEdit->text());
    });

    connect(cancelButton, &QPushButton::clicked, this, [this]() {
        if (m_process && m_process->state() != QProcess::NotRunning) {
            m_isCancelled = true;
            cancelButton->setEnabled(false);
            statusLabel->setText("인코딩 중단 중...");
            m_process->kill();
        }
    });
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
    if (!m_process && event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event) {
    if (m_process) return;

    const QList<QUrl> urls = event->mimeData()->urls();
    if (!urls.isEmpty()) {
        QString filePath = urls.first().toLocalFile();
        if (QFileInfo(filePath).isFile()) {
            setInputFile(filePath);
        }
    }
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_detectThread && m_detectThread->isRunning()) {
        m_detectThread->requestInterruption();
        m_detectThread->wait();
    }

    if (m_process && m_process->state() != QProcess::NotRunning) {
        auto reply = QMessageBox::question(
            this,
            "종료 확인",
            "인코딩이 진행 중입니다. 작업을 중단하고 종료하시겠습니까?",
            QMessageBox::Yes | QMessageBox::No
            );
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }

        m_isCancelled = true;
        m_process->disconnect();
        m_process->kill();
        m_process->waitForFinished(1000);

        if (!m_currentOutputPath.isEmpty() && QFile::exists(m_currentOutputPath)) {
            QFile::remove(m_currentOutputPath);
        }
    }

    event->accept();
}
