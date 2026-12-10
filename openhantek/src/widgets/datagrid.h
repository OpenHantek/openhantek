// SPDX-License-Identifier: GPL-2.0+

#pragma once

#include <QGroupBox>
#include <QPalette>

class QPushButton;
class QButtonGroup;
class QLabel;
class QGridLayout;

class DataGrid : public QGroupBox
{
    Q_OBJECT
public:
    explicit DataGrid(QWidget *parent = nullptr);

    struct CursorInfo {
        QPalette palette;       ///< The widget's palette
        QPushButton *selector;  ///< The name of the channel
        QPushButton *shape;     ///< The cursor shape
        QLabel *deltaXLabel;    ///< The horizontal distance between cursors
        QLabel *deltaYLabel;    ///< The vertical distance between cursors
        QLabel *absXLabel;      ///< Absolute X positions (marker 1 - marker 2)
        QLabel *absYLabel;      ///< Absolute Y positions (marker 1 - marker 2)

        CursorInfo();
        void configure(const QString &text, const QColor &bgColor, const QColor &fgColor);
    };

    unsigned addItem(const QString &text, const QColor &fgColor);
    void setBackgroundColor(const QColor &bgColor);
    void configureItem(unsigned index, const QColor &fgColor);
    void updateInfo(unsigned index, bool visible, const QString &strShape = QString(),
                    const QString &strX = QString(), const QString &strY = QString(),
                    const QString &strAbsX = QString(), const QString &strAbsY = QString());

signals:
    void itemSelected(unsigned index);
    void itemUpdated(unsigned index);

public slots:
    void selectItem(unsigned index);
    void finalizeLayout();  // Apply stretch to last item's spacer

private:
    QColor backgroundColor;
    QButtonGroup *cursorsSelectorGroup;
    QGridLayout *cursorsLayout;
    std::vector<CursorInfo> items;
};
