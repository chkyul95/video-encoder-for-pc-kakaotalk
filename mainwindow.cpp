#include "mainwindow.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    auto *central = new QWidget(this);
    auto *layout = new QHBoxLayout(central);

    auto *dirEdit = new QLineEdit(central);
    dirEdit->setPlaceholderText("폴더 경로를 입력하거나 선택하세요...");

    auto *browseBtn = new QPushButton("찾아보기...", central);

    layout->addWidget(dirEdit);
    layout->addWidget(browseBtn);

    setCentralWidget(central);

    connect(browseBtn, &QPushButton::clicked, this, [this, dirEdit]() {
        QString startDir = dirEdit->text().isEmpty() ? QDir::homePath() : dirEdit->text();

        QString selectedDir = QFileDialog::getExistingDirectory(this, "디렉토리 선택", startDir, QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

        if (!selectedDir.isEmpty()) {
            dirEdit->setText(selectedDir);
        }
    });


}


