// SPDX-License-Identifier: GPL-2.0+

#include "datagrid.h"

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QButtonGroup>

DataGrid::DataGrid(QWidget *parent) : QGroupBox(parent)
{
    cursorsLayout = new QGridLayout();
    cursorsLayout->setSpacing(0);
    cursorsLayout->setContentsMargins(0, 0, 0, 0);
    cursorsSelectorGroup = new QButtonGroup();
    cursorsSelectorGroup->setExclusive(true);

    connect(cursorsSelectorGroup,
            static_cast<void(QButtonGroup::*)(int)>(&QButtonGroup::idPressed), [this] (int index) {
        emit itemSelected(index);
    });

    setLayout(cursorsLayout);
    setFixedWidth(220);
    setContentsMargins(0, 0, 0, 0);
    setStyleSheet("QGroupBox { border: none; margin: 0px; padding: 0px; }");
}

DataGrid::CursorInfo::CursorInfo() {
    selector = new QPushButton();
    selector->setCheckable(true);
    shape = new QPushButton();
    deltaXLabel = new QLabel();
    deltaXLabel->setAlignment(Qt::AlignRight);
    deltaXLabel->setFont(QFont("Monospace", 8));
    deltaXLabel->setMargin(0);
    deltaYLabel = new QLabel();
    deltaYLabel->setAlignment(Qt::AlignRight);
    deltaYLabel->setFont(QFont("Monospace", 8));
    deltaYLabel->setMargin(0);
    absXLabel = new QLabel();
    absXLabel->setAlignment(Qt::AlignRight);
    absXLabel->setFont(QFont("Monospace", 8));
    absXLabel->setMargin(0);
    absYLabel = new QLabel();
    absYLabel->setAlignment(Qt::AlignRight);
    absYLabel->setFont(QFont("Monospace", 8));
    absYLabel->setMargin(0);
}

void DataGrid::CursorInfo::configure(const QString &text, const QColor &bgColor, const QColor &fgColor) {
    palette.setColor(QPalette::Window, bgColor);
    palette.setColor(QPalette::WindowText, fgColor);

    selector->setText(text);
    selector->setStyleSheet(QString(R"(
        QPushButton {
            color: %2;
            background-color: %1;
            border: 1px solid %2;
        }
        QPushButton:checked {
            color: %1;
            background-color: %2;
        }
        QPushButton:disabled {
            color: %3;
            border: 1px dotted %2;
        }
    )").arg(bgColor.name(QColor::HexArgb))
       .arg(fgColor.name(QColor::HexArgb))
       .arg(fgColor.darker().name(QColor::HexArgb)));

    shape->setStyleSheet(QString(R"(
        QPushButton {
            color: %2;
            background-color: %1;
            border: none
        }
    )").arg(bgColor.name(QColor::HexArgb))
       .arg(fgColor.name(QColor::HexArgb)));

    deltaXLabel->setPalette(palette);
    deltaYLabel->setPalette(palette);
    absXLabel->setPalette(palette);
    absYLabel->setPalette(palette);
}

void DataGrid::setBackgroundColor(const QColor &bgColor) {
    backgroundColor = bgColor;
    for (auto it : items) {
        it.configure(it.selector->text(), bgColor, it.palette.color(QPalette::WindowText));
    }
}

void DataGrid::configureItem(unsigned index, const QColor &fgColor) {
    if (index < items.size()) {
        items[index].configure(items[index].selector->text(), backgroundColor, fgColor);
    }
}

unsigned DataGrid::addItem(const QString &text, const QColor &fgColor) {
    unsigned index = items.size();
    items.resize(index + 1);

    CursorInfo& info = items.at(index);
    info.configure(text, backgroundColor, fgColor);
    cursorsSelectorGroup->addButton(info.selector, index);

    connect(info.shape, &QPushButton::clicked, [this, index] () {
        emit itemUpdated(index);
    });

    // Layout: 5 rows per item
    // Row 0: selector + shape
    // Row 1: delta X + delta Y
    // Row 2: abs X (M1 - M2 unit)
    // Row 3: abs Y (M1 - M2 unit)
    // Row 4: spacer (between items)
    int baseRow = 5 * index;
    cursorsLayout->addWidget(info.selector, baseRow, 0);
    cursorsLayout->addWidget(info.shape, baseRow, 1);
    cursorsLayout->addWidget(info.deltaXLabel, baseRow + 1, 0);
    cursorsLayout->addWidget(info.deltaYLabel, baseRow + 1, 1);
    // absX and absY each take full width (span 2 columns)
    cursorsLayout->addWidget(info.absXLabel, baseRow + 2, 0, 1, 2);
    cursorsLayout->addWidget(info.absYLabel, baseRow + 3, 0, 1, 2);
    
    // Spacer row between items - height equivalent to one number row
    cursorsLayout->setRowMinimumHeight(baseRow + 4, 20);
    cursorsLayout->setRowStretch(baseRow, 0);
    // Don't set stretch here - we'll apply it only to the last spacer after all items are added
    cursorsLayout->setRowMinimumHeight(baseRow + 1, 0);
    cursorsLayout->setRowMinimumHeight(baseRow + 2, 0);
    cursorsLayout->setRowMinimumHeight(baseRow + 3, 0);

    return index;
}

void DataGrid::updateInfo(unsigned index, bool visible, const QString &strShape, const QString &strX, const QString &strY,
                          const QString &strAbsX, const QString &strAbsY) {
    if (index >= items.size()) return;
    CursorInfo &info = items.at(index);
    info.selector->setEnabled(visible);
    if (visible) {
         info.shape->setText(strShape);
         info.deltaXLabel->setText(strX);
         info.deltaYLabel->setText(strY);
         info.absXLabel->setText(strAbsX);
         info.absYLabel->setText(strAbsY);
    } else {
        info.shape->setText(QString());
        info.deltaXLabel->setText(QString());
        info.deltaYLabel->setText(QString());
        info.absXLabel->setText(QString());
        info.absYLabel->setText(QString());
    }
}

void DataGrid::selectItem(unsigned index) {
    if (index >= items.size()) return;
    items[index].selector->setChecked(true);
}

void DataGrid::finalizeLayout() {
    // Apply stretch only to the last item's spacer row (baseRow + 4)
    if (!items.empty()) {
        int lastBaseRow = 5 * (items.size() - 1);
        cursorsLayout->setRowStretch(lastBaseRow + 4, 1);
    }
}
