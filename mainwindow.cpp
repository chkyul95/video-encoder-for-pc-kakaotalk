#include "mainwindow.h"

void onStartClicked() {

}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    auto *central = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(central);

    auto *dirLayout = new QHBoxLayout();
    auto *dirEdit = new QLineEdit(central);
    dirEdit->setPlaceholderText("폴더 경로를 입력하거나 선택하세요...");
    auto *browseBtn = new QPushButton("찾아보기...", central);

    dirLayout->addWidget(dirEdit);
    dirLayout->addWidget(browseBtn);

    auto *codecGroup = new QGroupBox("코덱 설정", central);
    auto *codecLayout = new QHBoxLayout(codecGroup);
    auto *radio_hevc = new QRadioButton("HEVC", central);
    auto *radio_av1 = new QRadioButton("AV1", central);

    radio_hevc->setChecked(true);

    auto *group = new QButtonGroup(this);
    group->addButton(radio_hevc, 0);
    group->addButton(radio_av1, 1);

    codecLayout->addWidget(radio_hevc);
    codecLayout->addWidget(radio_av1);
    codecLayout->addStretch();

    auto *startButton = new QPushButton("인코딩 시작", central);

    mainLayout->addLayout(dirLayout);
    mainLayout->addWidget(codecGroup);
    mainLayout->addWidget(startButton);

    setCentralWidget(central);

    connect(browseBtn, &QPushButton::clicked, this, [this, dirEdit]() {
        QString startDir = dirEdit->text().isEmpty() ? QDir::homePath() : dirEdit->text();

        QString selectedDir = QFileDialog::getExistingDirectory(this, "디렉토리 선택", startDir, QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

        if (!selectedDir.isEmpty()) {
            dirEdit->setText(selectedDir);
        }
    });

    connect(startButton, &QPushButton::clicked, this, &onStartClicked);
}


