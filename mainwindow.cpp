#include "mainwindow.h"

#include <QDebug>
#include <QMessageBox>

void MainWindow::startEncoding(const QString &inputPath, const QString &outputPath) {
    if (m_process) return;

    if (inputPath.isEmpty() || !QFileInfo::exists(inputPath)) {
        QMessageBox::warning(this, "경고", "입력 영상 파일이 올바르지 않습니다.");
        return;
    }
    if (outputPath.isEmpty()) {
        QMessageBox::warning(this, "경고", "출력 파일 경로를 지정해 주세요.");
        return;
    }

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
                Q_UNUSED(currentUs);
            }
        }
    });

    connect(m_process, &QProcess::readyReadStandardError, this, [this]() {
        qDebug() << m_process->readAllStandardError();
    });

    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            qDebug() << "인코딩 성공!";
            QMessageBox::information(this, "완료", "인코딩이 완료되었습니다.");
        } else {
            qDebug() << "인코딩 실패 또는 강제 종료";
            QMessageBox::critical(this, "오류", "인코딩 중 오류가 발생했습니다.");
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

    codecLayout->addWidget(radio_hevc);
    codecLayout->addWidget(radio_av1);
    codecLayout->addStretch();

    startButton = new QPushButton("인코딩 시작", central);

    mainLayout->addLayout(inputLayout);
    mainLayout->addLayout(outputLayout);
    mainLayout->addWidget(codecGroup);
    mainLayout->addWidget(startButton);

    setCentralWidget(central);

    setWindowTitle("PC카톡용 동영상 인코더");
    resize(400, 150);

    connect(inputBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString startDir = inputEdit->text().isEmpty() ? QDir::homePath() : inputEdit->text();

        QString selectedFile = QFileDialog::getOpenFileName(
            this,
            "입력 영상 선택",
            startDir,
            "비디오 파일 (*.mp4 *.mkv *.avi *.mov *.wmv *.flv);;모든 파일 (*.*)"
        );

        if (!selectedFile.isEmpty()) {
            inputEdit->setText(selectedFile);

            QFileInfo fi(selectedFile);
            QString defaultOutputPath = fi.dir().filePath(fi.baseName() + "_encoded.mp4");
            outputEdit->setText(defaultOutputPath);
        }
    });

    connect(outputBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString startPath = outputEdit->text().isEmpty() ? QDir::homePath() : outputEdit->text();

        QString saveFile = QFileDialog::getSaveFileName(
            this,
            "출력 영상 지정 위치",
            startPath,
            "MP4 파일 (*.mp4);;MKV 파일(*.mkv);;모든 파일 (*.*)"
        );

        if (!saveFile.isEmpty()) {
            outputEdit->setText(saveFile);
        }
    });

    connect(startButton, &QPushButton::clicked, this, [this]() {
        startEncoding(inputEdit->text(), outputEdit->text());
    });
}


