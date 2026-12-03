#include "mainwindow.h"

#include <QDebug>

void MainWindow::startEncoding(const QString &inputPath, const QString &outputPath) {
    if (m_process) return;
    startButton->setEnabled(false);

    m_process = new QProcess(this);

    QString ffmpegName =
#ifdef Q_OS_WIN
        "ffmpeg.exe";
#else
        "ffmpeg";
#endif
    QString ffmpegPath = QDir(QCoreApplication::applicationDirPath()).filePath(ffmpegName);

    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        qDebug() << "프로세스 실행 에러: " << error;
        if (error == QProcess::FailedToStart && m_process) {
            m_process->deleteLater();
            m_process = nullptr;
            startButton->setEnabled(true);
        }
    });

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]() {
        while (m_process->canReadLine()) {
            QString line = QString::fromUtf8(m_process->readLine()).trimmed();
            if (line.startsWith("out_time_us=")) {
                qint64 currentUs = line.mid(12).toLongLong();
            }
        }
    });

    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        qDebug() << m_process->readAllStandardError();
    });

    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            qDebug() << "인코딩 성공!";
        } else {
            qDebug() << "인코딩 실패 또는 강제 종료";
        }
        m_process->deleteLater();
        m_process = nullptr;
        startButton->setEnabled(true);
    });

    QString videoCodec = (group->checkedId() == 0) ? "libx265" : "libsvtav1";

    QStringList args;
    args << "-y"
         << "-i" << inputPath
         << "-c:v" << videoCodec
         << "-b:v" << "2000k"
         << "-progress" << "pipe:1"
         << outputPath;

    m_process->start(ffmpegPath, args);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    auto *central = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(central);

    auto *dirLayout = new QHBoxLayout();
    dirEdit = new QLineEdit(central);
    dirEdit->setPlaceholderText("폴더 경로를 입력하거나 선택하세요...");
    browseBtn = new QPushButton("찾아보기...", central);

    dirLayout->addWidget(dirEdit);
    dirLayout->addWidget(browseBtn);

    auto *codecGroup = new QGroupBox("코덱 설정", central);
    auto *codecLayout = new QHBoxLayout(codecGroup);
    radio_hevc = new QRadioButton("HEVC", central);
    radio_av1 = new QRadioButton("AV1", central);

    radio_hevc->setChecked(true);

    group = new QButtonGroup(this);
    group->addButton(radio_hevc, 0);
    group->addButton(radio_av1, 1);

    codecLayout->addWidget(radio_hevc);
    codecLayout->addWidget(radio_av1);
    codecLayout->addStretch();

    startButton = new QPushButton("인코딩 시작", central);

    mainLayout->addLayout(dirLayout);
    mainLayout->addWidget(codecGroup);
    mainLayout->addWidget(startButton);

    setCentralWidget(central);

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        QString startDir = dirEdit->text().isEmpty() ? QDir::homePath() : dirEdit->text();

        QString selectedDir = QFileDialog::getExistingDirectory(this, "디렉토리 선택", startDir, QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

        if (!selectedDir.isEmpty()) {
            dirEdit->setText(selectedDir);
        }
    });

    connect(startButton, &QPushButton::clicked, this, [this]() {
        QString inputPath = dirEdit->text();
        QString outputPath = ".";

        startEncoding(inputPath, outputPath);
    });
}


