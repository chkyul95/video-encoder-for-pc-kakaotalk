#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QHBoxLayout>
#include <QVBoxLayout>

#include <QButtonGroup>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    QLineEdit* dirEdit;
    QPushButton* browseBtn;

    QRadioButton* radio_hevc;
    QRadioButton* radio_av1;

    QButtonGroup* group;

    QPushButton* startButton;
};
#endif // MAINWINDOW_H
