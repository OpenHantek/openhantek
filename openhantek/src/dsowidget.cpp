// SPDX-License-Identifier: GPL-2.0+

#include <cmath>

#include <QApplication>
#include <QFileDialog>
#include <QGridLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>

#include "dsowidget.h"

#include "post/postprocessingsettings.h"
#include "post/graphgenerator.h"
#include "post/ppresult.h"

#include "utils/printutils.h"

#include "glscope.h"
#include "scopesettings.h"
#include "viewconstants.h"
#include "viewsettings.h"
#include "widgets/levelslider.h"
#include "widgets/datagrid.h"

static int zoomScopeRow = 0;

DsoWidget::DsoWidget(DsoSettingsScope *scope, DsoSettingsView *view, const Dso::ControlSpecification *spec,
                     QWidget *parent, Qt::WindowFlags flags)
    : QWidget(parent, flags), scope(scope), view(view), spec(spec), mainScope(GlScope::createNormal(scope, view)),
      zoomScope(GlScope::createZoomed(scope, view)) {

    // Palette for this widget
    QPalette palette;
    palette.setColor(QPalette::Window, view->screen.background);
    palette.setColor(QPalette::WindowText, view->screen.text);

    setupSliders(mainSliders);
    setupSliders(zoomSliders);

    connect(mainScope, &GlScope::markerMoved, [this](unsigned cursorIndex, unsigned marker) {
        mainSliders.markerSlider->setValue(marker, this->scope->getMarker(marker));
        mainScope->updateCursor(cursorIndex);
        zoomScope->updateCursor(cursorIndex);
        if (cursorIndex == 0) updateMarkerDetails(); // Only horizontal cursor affects marker positions
    });
    connect(zoomScope, &GlScope::markerMoved, [this](unsigned cursorIndex, unsigned marker) {
        mainScope->updateCursor(cursorIndex);
        zoomScope->updateCursor(cursorIndex);
        if (cursorIndex == 0) updateMarkerDetails();
    });

    // The table for the settings
    settingsTriggerLabel = new QLabel();
    settingsTriggerLabel->setMinimumWidth(160);
    settingsTriggerLabel->setIndent(5);
    settingsRecordLengthLabel = new QLabel();
    settingsRecordLengthLabel->setAlignment(Qt::AlignRight);
    settingsRecordLengthLabel->setPalette(palette);
    settingsSamplerateLabel = new QLabel();
    settingsSamplerateLabel->setAlignment(Qt::AlignRight);
    settingsSamplerateLabel->setPalette(palette);
    settingsTimebaseLabel = new QLabel();
    settingsTimebaseLabel->setAlignment(Qt::AlignRight);
    settingsTimebaseLabel->setPalette(palette);
    settingsFrequencybaseLabel = new QLabel();
    settingsFrequencybaseLabel->setAlignment(Qt::AlignRight);
    settingsFrequencybaseLabel->setPalette(palette);
    swTriggerStatus = new QLabel();
    swTriggerStatus->setMinimumWidth(30);
    swTriggerStatus->setText(tr("TR"));
    swTriggerStatus->setAlignment(Qt::AlignCenter);
    swTriggerStatus->setAutoFillBackground(true);
    swTriggerStatus->setVisible(false);
    settingsLayout = new QHBoxLayout();
    settingsLayout->addWidget(swTriggerStatus);
    settingsLayout->addWidget(settingsTriggerLabel);
    settingsLayout->addWidget(settingsRecordLengthLabel, 1);
    settingsLayout->addWidget(settingsSamplerateLabel, 1);
    settingsLayout->addWidget(settingsTimebaseLabel, 1);
    settingsLayout->addWidget(settingsFrequencybaseLabel, 1);

    // The table for the marker details


    // The table for the measurements
    QPalette tablePalette = palette;
    measurementLayout = new QGridLayout();
    measurementLayout->setColumnMinimumWidth(0, 64);
    measurementLayout->setColumnStretch(1, 2);
    measurementLayout->setColumnStretch(2, 2);
    measurementLayout->setColumnStretch(3, 3);
    measurementLayout->setColumnStretch(4, 3);
    measurementLayout->setColumnStretch(5, 2);

    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        int row = channel; // Start at row 0 (no headers)
        tablePalette.setColor(QPalette::WindowText, view->screen.voltage[channel]);
        // Combined channel info: name + mode + range + spectrum span
        measurementNameLabel.push_back(new QLabel());
        measurementNameLabel[channel]->setPalette(tablePalette);
        measurementNameLabel[channel]->setToolTip(tr("Channel name, coupling mode, voltage range, spectrum span"));
        measurementAmplitudeLabel.push_back(new QLabel());
        measurementAmplitudeLabel[channel]->setAlignment(Qt::AlignRight);
        measurementAmplitudeLabel[channel]->setPalette(palette);
        measurementAmplitudeLabel[channel]->setToolTip(tr("Measured peak-to-peak amplitude (Vpp)"));
        measurementFrequencyLabel.push_back(new QLabel());
        measurementFrequencyLabel[channel]->setAlignment(Qt::AlignRight);
        measurementFrequencyLabel[channel]->setPalette(palette);
        measurementFrequencyLabel[channel]->setToolTip(tr("Frequency of the signal (autocorrelation)"));
        
        measurementMarker1Label.push_back(new QLabel());
        measurementMarker1Label[channel]->setAlignment(Qt::AlignRight);
        measurementMarker1Label[channel]->setPalette(palette);
        measurementMarker1Label[channel]->setToolTip(tr("Voltage at active cursor position (horizontal time markers interpolate waveform; per-channel cursor uses its Y position)"));
        
        measurementMarker2Label.push_back(new QLabel());
        measurementMarker2Label[channel]->setAlignment(Qt::AlignRight);
        measurementMarker2Label[channel]->setPalette(palette);
        measurementMarker2Label[channel]->setToolTip(tr("Voltage at active cursor position (horizontal time markers interpolate waveform; per-channel cursor uses its Y position)"));
        
        measurementMarkerAvgLabel.push_back(new QLabel());
        measurementMarkerAvgLabel[channel]->setAlignment(Qt::AlignRight);
        measurementMarkerAvgLabel[channel]->setPalette(palette);
        measurementMarkerAvgLabel[channel]->setToolTip(tr("Average (signed mean) voltage between markers (horizontal time markers only)"));
        
        setMeasurementVisible(channel);
        measurementLayout->addWidget(measurementNameLabel[channel], row, 0);
        measurementLayout->addWidget(measurementMarker1Label[channel], row, 1);
        measurementLayout->addWidget(measurementMarker2Label[channel], row, 2);
        measurementLayout->addWidget(measurementMarkerAvgLabel[channel], row, 3);
        measurementLayout->addWidget(measurementAmplitudeLabel[channel], row, 4);
        measurementLayout->addWidget(measurementFrequencyLabel[channel], row, 5);
        if ((unsigned)channel < spec->channels)
            updateVoltageCoupling((unsigned)channel);
        else
            updateMathMode();
        updateVoltageDetails((unsigned)channel);
        updateSpectrumDetails((unsigned)channel);
    }

    // Cursors
    cursorDataGrid = new DataGrid(this);
    cursorDataGrid->setBackgroundColor(view->screen.background);
    cursorDataGrid->addItem(tr("Markers"), view->screen.text);
    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        cursorDataGrid->addItem(scope->voltage[channel].name, view->screen.voltage[channel]);
    }
    for (ChannelID channel = 0; channel < scope->spectrum.size(); ++channel) {
        cursorDataGrid->addItem(scope->spectrum[channel].name, view->screen.spectrum[channel]);
    }
    cursorDataGrid->selectItem(0);
    cursorDataGrid->finalizeLayout();

    connect(cursorDataGrid, &DataGrid::itemSelected, [this] (unsigned index) {
        mainScope->cursorSelected(index);
        zoomScope->cursorSelected(index);
    });
    connect(cursorDataGrid, &DataGrid::itemUpdated, [this, scope] (unsigned index) {
        unsigned channelCount = scope->countChannels();
        if (0 < index && index < channelCount + 1) {
            ChannelID channel = index - 1;
            if (scope->voltage[channel].used) {
                unsigned shape = (unsigned)scope->voltage[channel].cursor.shape;
                if (shape == DsoSettingsScopeCursor::NONE) {
                    scope->voltage[channel].cursor.shape = DsoSettingsScopeCursor::RECTANGULAR;
                } else {
                    scope->voltage[channel].cursor.shape = DsoSettingsScopeCursor::NONE;
                }
            }
        } else if (channelCount < index && index < 2 * channelCount + 1) {
            ChannelID channel = index - channelCount - 1;
            if (scope->spectrum[channel].used) {
                unsigned shape = (unsigned)scope->spectrum[channel].cursor.shape;
                if (shape == DsoSettingsScopeCursor::NONE) {
                    scope->spectrum[channel].cursor.shape = DsoSettingsScopeCursor::RECTANGULAR;
                } else {
                    scope->spectrum[channel].cursor.shape = DsoSettingsScopeCursor::NONE;
                }
            }
        }
        updateMarkerDetails();
        mainScope->updateCursor(index);
        zoomScope->updateCursor(index);
    });

    scope->horizontal.cursor.shape = DsoSettingsScopeCursor::VERTICAL;

    // The layout for the widgets
    mainLayout = new QGridLayout();
    mainLayout->setColumnStretch(3, 1); // Scopes increase their size
    // Bars around the scope, needed because the slider-drawing-area is outside
    // the scope at min/max
    mainLayout->setColumnMinimumWidth(2, mainSliders.triggerPositionSlider->preMargin());
    mainLayout->setColumnMinimumWidth(4, mainSliders.triggerPositionSlider->postMargin());
    mainLayout->setSpacing(0);
    int row = 0;
    mainLayout->addLayout(settingsLayout, row++, 1, 1, 5);
    // 5x5 box for mainScope & mainSliders
    mainLayout->setRowMinimumHeight(row + 1, mainSliders.offsetSlider->preMargin());
    mainLayout->setRowMinimumHeight(row + 3, mainSliders.offsetSlider->postMargin());
    mainLayout->setRowStretch(row + 2, 1);
    mainLayout->addWidget(mainScope, row + 2, 3);
    mainLayout->addWidget(mainSliders.offsetSlider, row + 1, 1, 3, 2, Qt::AlignRight);
    mainLayout->addWidget(mainSliders.triggerPositionSlider, row, 2, 2, 3, Qt::AlignBottom);
    mainLayout->addWidget(mainSliders.triggerLevelSlider, row + 1, 4, 3, 2, Qt::AlignLeft);
    mainLayout->addWidget(mainSliders.markerSlider, row + 3, 2, 2, 3, Qt::AlignTop);
    row += 5;
    mainLayout->setRowMinimumHeight(row++, 4);
    // 5x5 box for zoomScope & zoomSliders
    zoomScopeRow = row + 2;
    mainLayout->addWidget(zoomScope, zoomScopeRow, 3);
    mainLayout->addWidget(zoomSliders.offsetSlider, row + 1, 1, 3, 2, Qt::AlignRight);
    mainLayout->addWidget(zoomSliders.triggerPositionSlider, row, 2, 2, 3, Qt::AlignBottom);
    mainLayout->addWidget(zoomSliders.triggerLevelSlider, row + 1, 4, 3, 2, Qt::AlignLeft);
    row += 5;
    // Separator and embedded measurementLayout
    mainLayout->setRowMinimumHeight(row++, 8);
    mainLayout->addLayout(measurementLayout, row++, 1, 1, 5);

    updateCursorGrid(view->cursorsVisible);

    // The widget itself
    setPalette(palette);
    setBackgroundRole(QPalette::Window);
    setAutoFillBackground(true);
    setLayout(mainLayout);

    // Connect change-signals of sliders
    connect(mainSliders.offsetSlider, &LevelSlider::valueChanged, this, &DsoWidget::updateOffset);
    connect(zoomSliders.offsetSlider, &LevelSlider::valueChanged, this, &DsoWidget::updateOffset);

    connect(mainSliders.triggerPositionSlider, &LevelSlider::valueChanged, [this](int index, double value) {
        updateTriggerPosition(index, value, true);
    });
    connect(zoomSliders.triggerPositionSlider, &LevelSlider::valueChanged, [this](int index, double value) {
        updateTriggerPosition(index, value, false);
    });

    connect(mainSliders.triggerLevelSlider, &LevelSlider::valueChanged, this, &DsoWidget::updateTriggerLevel);
    connect(zoomSliders.triggerLevelSlider, &LevelSlider::valueChanged, this, &DsoWidget::updateTriggerLevel);

    connect(mainSliders.markerSlider, &LevelSlider::valueChanged, [this](int index, double value) {
        updateMarker(index, value);
        mainScope->updateCursor();
        zoomScope->updateCursor();
    });
    zoomSliders.markerSlider->setEnabled(false);
}

void DsoWidget::updateCursorGrid(bool enabled) {
    if (!enabled) {
        cursorDataGrid->selectItem(0);
        cursorDataGrid->setParent(nullptr);
        mainScope->cursorSelected(0);
        zoomScope->cursorSelected(0);
        return;
    }

    switch (view->cursorGridPosition) {
    case Qt::LeftToolBarArea:
        if (mainLayout->itemAtPosition(0, 0) == nullptr) {
            cursorDataGrid->setParent(nullptr);
            mainLayout->addWidget(cursorDataGrid, 0, 0, mainLayout->rowCount(), 1);
        }
        break;
    case Qt::RightToolBarArea:
        if (mainLayout->itemAtPosition(0, 6) == nullptr) {
            cursorDataGrid->setParent(nullptr);
            mainLayout->addWidget(cursorDataGrid, 0, 6, mainLayout->rowCount(), 1);
        }
        break;
    default:
        if (cursorDataGrid->parent() != nullptr) {
            cursorDataGrid->setParent(nullptr);
        }
        break;
    }
}

void DsoWidget::setupSliders(DsoWidget::Sliders &sliders) {
    // The offset sliders for all possible channels
    sliders.offsetSlider = new LevelSlider(Qt::RightArrow);
    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        sliders.offsetSlider->addSlider(scope->voltage[channel].name, channel);
        sliders.offsetSlider->setColor(channel, view->screen.voltage[channel]);
        sliders.offsetSlider->setLimits(channel, -DIVS_VOLTAGE / 2, DIVS_VOLTAGE / 2);
        sliders.offsetSlider->setStep(channel, 0.2);
        sliders.offsetSlider->setValue(channel, scope->voltage[channel].offset);
        sliders.offsetSlider->setIndexVisible(channel, scope->voltage[channel].used);
    }
    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        sliders.offsetSlider->addSlider(scope->spectrum[channel].name, scope->voltage.size() + channel);
        sliders.offsetSlider->setColor(scope->voltage.size() + channel, view->screen.spectrum[channel]);
        sliders.offsetSlider->setLimits(scope->voltage.size() + channel, -DIVS_VOLTAGE / 2, DIVS_VOLTAGE / 2);
        sliders.offsetSlider->setStep(scope->voltage.size() + channel, 0.2);
        sliders.offsetSlider->setValue(scope->voltage.size() + channel, scope->spectrum[channel].offset);
        sliders.offsetSlider->setIndexVisible(scope->voltage.size() + channel, scope->spectrum[channel].used);
    }

    // The triggerPosition slider
    sliders.triggerPositionSlider = new LevelSlider(Qt::DownArrow);
    sliders.triggerPositionSlider->addSlider();
    sliders.triggerPositionSlider->setLimits(0, 0.0, 1.0);
    sliders.triggerPositionSlider->setStep(0, 0.2 / (double)DIVS_TIME);
    sliders.triggerPositionSlider->setValue(0, scope->trigger.position);
    sliders.triggerPositionSlider->setIndexVisible(0, true);

    // The sliders for the trigger levels
    sliders.triggerLevelSlider = new LevelSlider(Qt::LeftArrow);
    for (ChannelID channel = 0; channel < spec->channels; ++channel) {
        sliders.triggerLevelSlider->addSlider((int)channel);
        sliders.triggerLevelSlider->setColor(channel,
                                             (!scope->trigger.special && channel == scope->trigger.source)
                                                 ? view->screen.voltage[channel]
                                                 : view->screen.voltage[channel].darker());
        adaptTriggerLevelSlider(sliders, channel);
        sliders.triggerLevelSlider->setValue(channel, scope->voltage[channel].trigger);
        sliders.triggerLevelSlider->setIndexVisible(channel, scope->voltage[channel].used);
    }

    // The marker slider
    sliders.markerSlider = new LevelSlider(Qt::UpArrow);
    for (int marker = 0; marker < MARKER_COUNT; ++marker) {
        sliders.markerSlider->addSlider(QString::number(marker + 1), marker);
        sliders.markerSlider->setLimits(marker, -DIVS_TIME / 2, DIVS_TIME / 2);
        sliders.markerSlider->setStep(marker, MARKER_STEP);
        sliders.markerSlider->setValue(marker, scope->horizontal.cursor.pos[marker].x());
        sliders.markerSlider->setIndexVisible(marker, true);
    }
}

/// \brief Set the trigger level sliders minimum and maximum to the new values.
void DsoWidget::adaptTriggerLevelSlider(DsoWidget::Sliders &sliders, ChannelID channel) {
    sliders.triggerLevelSlider->setLimits((int)channel,
                                          (-DIVS_VOLTAGE / 2 - scope->voltage[channel].offset) * scope->gain(channel),
                                          (DIVS_VOLTAGE / 2 - scope->voltage[channel].offset) * scope->gain(channel));
    sliders.triggerLevelSlider->setStep((int)channel, scope->gain(channel) * 0.05);
}

/// \brief Show/Hide a line of the measurement table.
void DsoWidget::setMeasurementVisible(ChannelID channel) {

    bool visible = scope->voltage[channel].used || scope->spectrum[channel].used;

    measurementNameLabel[channel]->setVisible(visible);

    measurementAmplitudeLabel[channel]->setVisible(visible);
    measurementFrequencyLabel[channel]->setVisible(visible);
    if (!visible) {
        measurementAmplitudeLabel[channel]->setText(QString());
        measurementFrequencyLabel[channel]->setText(QString());
    }

    // Marker voltage labels visible when channel is used (show instantaneous values, empty if no cursors)
    if (channel < measurementMarker1Label.size()) {
        measurementMarker1Label[channel]->setVisible(visible);
        measurementMarker2Label[channel]->setVisible(visible);
        measurementMarkerAvgLabel[channel]->setVisible(visible);
        if (!visible) {
            measurementMarker1Label[channel]->setText(QString());
            measurementMarker2Label[channel]->setText(QString());
            measurementMarkerAvgLabel[channel]->setText(QString());
        }
    }
}



/// \brief Update the label about the marker measurements
void DsoWidget::updateMarkerDetails() {
    double divs = fabs(scope->horizontal.cursor.pos[1].x() - scope->horizontal.cursor.pos[0].x());
    double time = divs * scope->horizontal.timebase;
    double freq = divs * scope->horizontal.frequencybase;

    if (view->zoom) {
        // Zoom info now only in sidebar
    }



    int index = 0;
    // Horizontal time markers (index 0): show absolute marker positions
    double markerTime0 = (scope->horizontal.cursor.pos[0].x() + DIVS_TIME/2) * scope->horizontal.timebase;
    double markerTime1 = (scope->horizontal.cursor.pos[1].x() + DIVS_TIME/2) * scope->horizontal.timebase;
    double markerFreq0 = (scope->horizontal.cursor.pos[0].x() + DIVS_TIME/2) * scope->horizontal.frequencybase;
    double markerFreq1 = (scope->horizontal.cursor.pos[1].x() + DIVS_TIME/2) * scope->horizontal.frequencybase;
    cursorDataGrid->updateInfo(index++, true, QString(),
        valueToString(time, UNIT_SECONDS, 4), valueToString(freq, UNIT_HERTZ, 4),
        QString(tr("%1 - %2")).arg(valueToString(markerTime0, UNIT_SECONDS, 4)).arg(valueToString(markerTime1, UNIT_SECONDS, 4)),
        QString(tr("%1 - %2")).arg(valueToString(markerFreq0, UNIT_HERTZ, 4)).arg(valueToString(markerFreq1, UNIT_HERTZ, 4))
    );

    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        if (scope->voltage[channel].used) {
            QPointF p0 = scope->voltage[channel].cursor.pos[0];
            QPointF p1 = scope->voltage[channel].cursor.pos[1];
            cursorDataGrid->updateInfo(index, true,
                scope->voltage[channel].cursor.shape != DsoSettingsScopeCursor::NONE ? tr("ON") : tr("OFF"),
                valueToString(fabs(p1.x() - p0.x()) * scope->horizontal.timebase, UNIT_SECONDS, 4),
                valueToString(fabs(p1.y() - p0.y()) * scope->gain(channel), UNIT_VOLTS, 4),
                QString(tr("%1 - %2")).arg(valueToString((p0.x() + DIVS_TIME/2) * scope->horizontal.timebase, UNIT_SECONDS, 4)).arg(valueToString((p1.x() + DIVS_TIME/2) * scope->horizontal.timebase, UNIT_SECONDS, 4)),
                QString(tr("%1 - %2")).arg(valueToString((p0.y() - scope->voltage[channel].offset) * scope->gain(channel), UNIT_VOLTS, 4)).arg(valueToString((p1.y() - scope->voltage[channel].offset) * scope->gain(channel), UNIT_VOLTS, 4))
            );  // close updateInfo call
        } else {
            cursorDataGrid->updateInfo(index, false);
        }
        ++index;
    }
    for (ChannelID channel = 0; channel < scope->spectrum.size(); ++channel) {
        if (scope->spectrum[channel].used) {
            QPointF p0 = scope->spectrum[channel].cursor.pos[0];
            QPointF p1 = scope->spectrum[channel].cursor.pos[1];
            cursorDataGrid->updateInfo(index, true,
                scope->spectrum[channel].cursor.shape != DsoSettingsScopeCursor::NONE ? tr("ON") : tr("OFF"),
                valueToString(fabs(p1.x() - p0.x()) * scope->horizontal.frequencybase, UNIT_HERTZ, 4),
                valueToString(fabs(p1.y() - p0.y()) * scope->spectrum[channel].magnitude, UNIT_DECIBEL, 4),
                QString(tr("%1 - %2")).arg(valueToString((p0.x() + DIVS_TIME/2) * scope->horizontal.frequencybase, UNIT_HERTZ, 4)).arg(valueToString((p1.x() + DIVS_TIME/2) * scope->horizontal.frequencybase, UNIT_HERTZ, 4)),
                QString(tr("%1 - %2")).arg(valueToString((p0.y() - scope->spectrum[channel].offset) * scope->spectrum[channel].magnitude, UNIT_DECIBEL, 4)).arg(valueToString((p1.y() - scope->spectrum[channel].offset) * scope->spectrum[channel].magnitude, UNIT_DECIBEL, 4))
            );  // close updateInfo call
        } else {
            cursorDataGrid->updateInfo(index, false);
        }
        ++index;
    }

    // Update marker voltage values in measurement table
    // Determine which cursor is active (0 = horizontal time markers, 1+ = per-channel)
    unsigned activeCursor = 0; // Default to horizontal time markers
    // Check if a per-channel cursor is active and ON
    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        if (scope->voltage[channel].used && scope->voltage[channel].cursor.shape != DsoSettingsScopeCursor::NONE) {
            activeCursor = channel + 1;
            break;
        }
    }
    for (ChannelID channel = 0; channel < scope->spectrum.size(); ++channel) {
        if (scope->spectrum[channel].used && scope->spectrum[channel].cursor.shape != DsoSettingsScopeCursor::NONE) {
            activeCursor = scope->voltage.size() + channel + 1;
            break;
        }
    }

    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        if (!scope->voltage[channel].used || channel >= measurementMarker1Label.size()) {
            measurementMarker1Label[channel]->setText(QString());
            measurementMarker2Label[channel]->setText(QString());
            continue;
        }

        double voltage1 = 0.0, voltage2 = 0.0;
        bool valid = false;

        if (activeCursor == 0 || activeCursor != channel + 1) {
            // Horizontal time markers active, or another channel's cursor - interpolate from waveform
            // at the horizontal marker positions
            if (currentData && currentData->data(channel)) {
                const auto& samples = currentData->data(channel)->voltage.sample;
                const double interval = currentData->data(channel)->voltage.interval;
                if (!samples.empty() && interval > 0) {
                    const QPointF& m0 = scope->horizontal.cursor.pos[0];
                    const QPointF& m1 = scope->horizontal.cursor.pos[1];
                    
                    // Convert marker X position (in divs) to time, then to sample index
                    double time0 = (m0.x() + DIVS_TIME / 2) * scope->horizontal.timebase;
                    double time1 = (m1.x() + DIVS_TIME / 2) * scope->horizontal.timebase;
                    
                    double idx0 = time0 / interval;
                    double idx1 = time1 / interval;
                    
                    if (idx0 >= 0 && idx0 < samples.size() - 1) {
                        size_t i0 = (size_t)idx0;
                        double frac0 = idx0 - i0;
                        voltage1 = samples[i0] + frac0 * (samples[i0 + 1] - samples[i0]);
                        valid = true;
                    }
                    if (idx1 >= 0 && idx1 < samples.size() - 1) {
                        size_t i1 = (size_t)idx1;
                        double frac1 = idx1 - i1;
                        voltage2 = samples[i1] + frac1 * (samples[i1 + 1] - samples[i1]);
                        valid = true;
                    }
                }
            }
        }
        
        if (activeCursor == channel + 1) {
            // This channel's own cursor is active - use its Y positions (overrides interpolation)
            QPointF p0 = scope->voltage[channel].cursor.pos[0];
            QPointF p1 = scope->voltage[channel].cursor.pos[1];
            voltage1 = (p0.y() - scope->voltage[channel].offset) * scope->gain(channel);
            voltage2 = (p1.y() - scope->voltage[channel].offset) * scope->gain(channel);
            valid = true;
        }

        if (valid) {
            measurementMarker1Label[channel]->setText(valueToString(voltage1, UNIT_VOLTS, 3));
            measurementMarker2Label[channel]->setText(valueToString(voltage2, UNIT_VOLTS, 3));
        } else {
            measurementMarker1Label[channel]->setText(QString());
            measurementMarker2Label[channel]->setText(QString());
        }
    }

    // Update average (mean) and RMS between markers (only for horizontal time markers with data)
    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        if (!scope->voltage[channel].used || channel >= measurementMarkerAvgLabel.size()) {
            measurementMarkerAvgLabel[channel]->setText(QString());
            continue;
        }

        double mean = 0.0;
        bool valid = false;

        // Calculate average between horizontal time markers (marker 0) when waveform data available
        if (currentData && currentData->data(channel)) {
            const auto& samples = currentData->data(channel)->voltage.sample;
            const double interval = currentData->data(channel)->voltage.interval;
            if (!samples.empty() && interval > 0) {
                const QPointF& m0 = scope->horizontal.cursor.pos[0];
                const QPointF& m1 = scope->horizontal.cursor.pos[1];
                
                double time0 = (m0.x() + DIVS_TIME / 2) * scope->horizontal.timebase;
                double time1 = (m1.x() + DIVS_TIME / 2) * scope->horizontal.timebase;
                
                double idx0 = time0 / interval;
                double idx1 = time1 / interval;
                
                size_t start = (size_t)std::max(0.0, std::floor(std::min(idx0, idx1)));
                size_t end = (size_t)std::min(samples.size() - 1.0, std::ceil(std::max(idx0, idx1)));
                
                if (start < end && end < samples.size()) {
                    double sum = 0.0;
                    size_t count = 0;
                    for (size_t i = start; i <= end; ++i) {
                        sum += samples[i];
                        count++;
                    }
                    if (count > 0) {
                        mean = sum / count;          // signed mean (can be negative)
                        valid = true;
                    }
                }
            }
        }

        if (valid) {
            // Show signed mean (Avg) with sign, tooltip mentions both
            measurementMarkerAvgLabel[channel]->setText(valueToString(mean, UNIT_VOLTS, 4));
        } else {
            measurementMarkerAvgLabel[channel]->setText(QString());
        }
    }
}

/// \brief Update the label about the spectrum settings
void DsoWidget::updateSpectrumDetails(ChannelID channel) {
    setMeasurementVisible(channel);
    updateChannelInfoLabel(channel);
}

/// \brief Update the label about the trigger settings
void DsoWidget::updateTriggerDetails() {
    // Update the trigger details
    QPalette tablePalette = palette();
    tablePalette.setColor(QPalette::WindowText, view->screen.voltage[scope->trigger.source]);
    settingsTriggerLabel->setPalette(tablePalette);
    QString levelString = valueToString(scope->voltage[scope->trigger.source].trigger, UNIT_VOLTS, 3);
    QString pretriggerString = tr("%L1%").arg((int)(scope->trigger.position * 100 + 0.5));
    settingsTriggerLabel->setText(tr("%1  %2  %3  %4")
                                      .arg(scope->voltage[scope->trigger.source].name,
                                           Dso::slopeString(scope->trigger.slope), levelString, pretriggerString));

    /// \todo This won't work for special trigger sources
}

/// \brief Update the label about the voltage settings
void DsoWidget::updateVoltageDetails(ChannelID channel) {
    if (channel >= scope->voltage.size()) return;

    setMeasurementVisible(channel);
    updateChannelInfoLabel(channel);
}

/// \brief Update the combined channel info label (name + mode + range + spectrum span)
void DsoWidget::updateChannelInfoLabel(ChannelID channel) {
    if (channel >= scope->voltage.size()) return;

    QStringList parts;
    
    // Channel name
    parts.append(scope->voltage[channel].name);
    
    // Coupling mode (DC/AC) for hardware channels, Math mode for math channels
    if ((unsigned)channel < spec->channels) {
        parts.append(Dso::couplingString(scope->coupling(channel, spec)));
    } else {
        // Math channel - check the mode from couplingOrMathIndex
        Dso::MathMode mode = Dso::getMathMode(scope->voltage[channel]);
        parts.append(Dso::mathModeString(mode));
    }
    
    // Voltage range
    if (scope->voltage[channel].used) {
        double halfScale = scope->gain(channel) * DIVS_VOLTAGE / 2;
        parts.append(tr("±%1").arg(valueToString(halfScale, UNIT_VOLTS, 3)));
    }
    
    // Spectrum span
    if (scope->spectrum[channel].used) {
        double halfSpan = scope->spectrum[channel].magnitude * DIVS_VOLTAGE / 2;
        parts.append(tr("+%1").arg(valueToString(halfSpan, UNIT_DECIBEL, 0)));
    }
    
    measurementNameLabel[channel]->setText(parts.join("  "));
}

/// \brief Handles frequencybaseChanged signal from the horizontal dock.
/// \param frequencybase The frequencybase used for displaying the trace.
void DsoWidget::updateFrequencybase(double frequencybase) {
    settingsFrequencybaseLabel->setText(valueToString(frequencybase, UNIT_HERTZ, 4) + tr("/div"));
}

/// \brief Updates the samplerate field after changing the samplerate.
/// \param samplerate The samplerate set in the oscilloscope.
void DsoWidget::updateSamplerate(double samplerate) {
    settingsSamplerateLabel->setText(valueToString(samplerate, UNIT_SAMPLES, 4) + tr("/s"));
}

/// \brief Handles timebaseChanged signal from the horizontal dock.
/// \param timebase The timebase used for displaying the trace.
void DsoWidget::updateTimebase(double timebase) {
    settingsTimebaseLabel->setText(valueToString(timebase, UNIT_SECONDS, 4) + tr("/div"));

    updateMarkerDetails();
}

/// \brief Handles magnitudeChanged signal from the spectrum dock.
/// \param channel The channel whose magnitude was changed.
void DsoWidget::updateSpectrumMagnitude(ChannelID channel) { updateSpectrumDetails(channel); }

/// \brief Handles usedChanged signal from the spectrum dock.
/// \param channel The channel whose used-state was changed.
/// \param used The new used-state for the channel.
void DsoWidget::updateSpectrumUsed(ChannelID channel, bool used) {
    if (channel >= (unsigned int)scope->voltage.size()) return;

//    if (!used && cursorDataGrid->spectrumCursors[channel].selector->isChecked()) cursorDataGrid->selectItem(0);

    mainSliders.offsetSlider->setIndexVisible(scope->voltage.size() + channel, used);
    zoomSliders.offsetSlider->setIndexVisible(scope->voltage.size() + channel, used);

    updateSpectrumDetails(channel);
    updateMarkerDetails();
}

/// \brief Handles modeChanged signal from the trigger dock.
void DsoWidget::updateTriggerMode() { updateTriggerDetails(); }

/// \brief Handles slopeChanged signal from the trigger dock.
void DsoWidget::updateTriggerSlope() { updateTriggerDetails(); }

/// \brief Handles sourceChanged signal from the trigger dock.
void DsoWidget::updateTriggerSource() {
    // Change the colors of the trigger sliders
    if (scope->trigger.special || scope->trigger.source >= spec->channels) {
        mainSliders.triggerPositionSlider->setColor(0, view->screen.border);
        zoomSliders.triggerPositionSlider->setColor(0, view->screen.border);
    } else {
        mainSliders.triggerPositionSlider->setColor(0, view->screen.voltage[scope->trigger.source]);
        zoomSliders.triggerPositionSlider->setColor(0, view->screen.voltage[scope->trigger.source]);
    }

    for (ChannelID channel = 0; channel < spec->channels; ++channel) {
        QColor color = (!scope->trigger.special && channel == scope->trigger.source)
                           ? view->screen.voltage[channel]
                           : view->screen.voltage[channel].darker();
        mainSliders.triggerLevelSlider->setColor(channel, color);
        zoomSliders.triggerLevelSlider->setColor(channel, color);
    }

    updateTriggerDetails();
}

/// \brief Handles couplingChanged signal from the voltage dock.
/// \param channel The channel whose coupling was changed.
void DsoWidget::updateVoltageCoupling(ChannelID channel) {
    if (channel >= (unsigned int)scope->voltage.size()) return;

    updateChannelInfoLabel(channel);
}

/// \brief Handles modeChanged signal from the voltage dock.
void DsoWidget::updateMathMode() {
    updateChannelInfoLabel(spec->channels);
}

/// \brief Handles gainChanged signal from the voltage dock.
/// \param channel The channel whose gain was changed.
void DsoWidget::updateVoltageGain(ChannelID channel) {
    if (channel >= (unsigned int)scope->voltage.size()) return;

    if (channel < spec->channels) {
        adaptTriggerLevelSlider(mainSliders, channel);
        adaptTriggerLevelSlider(zoomSliders, channel);
    }

    updateVoltageDetails(channel);
    updateMarkerDetails();
}

/// \brief Handles usedChanged signal from the voltage dock.
/// \param channel The channel whose used-state was changed.
/// \param used The new used-state for the channel.
void DsoWidget::updateVoltageUsed(ChannelID channel, bool used) {
    if (channel >= (unsigned int)scope->voltage.size()) return;

//    if (!used && cursorDataGrid->voltageCursors[channel].selector->isChecked()) cursorDataGrid->selectItem(0);

    mainSliders.offsetSlider->setIndexVisible(channel, used);
    zoomSliders.offsetSlider->setIndexVisible(channel, used);

    mainSliders.triggerLevelSlider->setIndexVisible(channel, used);
    zoomSliders.triggerLevelSlider->setIndexVisible(channel, used);

    setMeasurementVisible(channel);
    updateVoltageDetails(channel);
    updateMarkerDetails();
}

/// \brief Change the record length.
void DsoWidget::updateRecordLength(unsigned long size) {
    settingsRecordLengthLabel->setText(valueToString(size, UNIT_SAMPLES, 4));
}

/// \brief Show/hide the zoom view.
void DsoWidget::updateZoom(bool enabled) {
    mainLayout->setRowStretch(zoomScopeRow, enabled ? 1 : 0);
    zoomScope->setVisible(enabled);

    if (enabled) {
        zoomSliders.offsetSlider->show();
        zoomSliders.triggerPositionSlider->show();
        zoomSliders.triggerLevelSlider->show();
    } else {
        zoomSliders.offsetSlider->hide();
        zoomSliders.triggerPositionSlider->hide();
        zoomSliders.triggerLevelSlider->hide();
    }

    updateMarkerDetails();

    repaint();
}

/// \brief Prints analyzed data.
void DsoWidget::showNew(std::shared_ptr<PPresult> data) {
    currentData = data; // Store for marker voltage interpolation

    mainScope->showData(data);
    zoomScope->showData(data);

    if (spec->isSoftwareTriggerDevice) {
        QPalette triggerLabelPalette = palette();
        triggerLabelPalette.setColor(QPalette::WindowText, Qt::black);
        triggerLabelPalette.setColor(QPalette::Window, data->softwareTriggerTriggered ? Qt::green : Qt::red);
        swTriggerStatus->setPalette(triggerLabelPalette);
        swTriggerStatus->setVisible(true);
    }

    updateRecordLength(data.get()->sampleCount());

    for (ChannelID channel = 0; channel < scope->voltage.size(); ++channel) {
        if (scope->voltage[channel].used && data.get()->data(channel)) {
            // Amplitude string representation (4 significant digits)
            measurementAmplitudeLabel[channel]->setText(
                valueToString(data.get()->data(channel)->computeAmplitude(), UNIT_VOLTS, 4));
            // Frequency string representation (5 significant digits)
            measurementFrequencyLabel[channel]->setText(
                valueToString(data.get()->data(channel)->frequency, UNIT_HERTZ, 5));
        }
    }

    updateMarkerDetails();
}

void DsoWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    // Apply settings and update measured values
    updateTriggerDetails();
    updateRecordLength(scope->horizontal.recordLength);
    updateFrequencybase(scope->horizontal.frequencybase);
    updateSamplerate(scope->horizontal.samplerate);
    updateTimebase(scope->horizontal.timebase);
    updateZoom(view->zoom);

    updateTriggerSource();
    adaptTriggerPositionSlider();
}

/// \brief Handles valueChanged signal from the offset sliders.
/// \param channel The channel whose offset was changed.
/// \param value The new offset for the channel.
void DsoWidget::updateOffset(ChannelID channel, double value) {
    if (channel < scope->voltage.size()) {
        scope->voltage[channel].offset = value;

        if (channel < spec->channels) {
            adaptTriggerLevelSlider(mainSliders, channel);
            adaptTriggerLevelSlider(zoomSliders, channel);
        }
    } else if (channel < scope->voltage.size() * 2)
        scope->spectrum[channel - scope->voltage.size()].offset = value;

    if (channel < scope->voltage.size() * 2) {
        if (mainSliders.offsetSlider->value(channel) != value) {
            const QSignalBlocker blocker(mainSliders.offsetSlider);
            mainSliders.offsetSlider->setValue(channel, value);
        }
        if (zoomSliders.offsetSlider->value(channel) != value) {
            const QSignalBlocker blocker(zoomSliders.offsetSlider);
            zoomSliders.offsetSlider->setValue(channel, value);
        }
    }

    emit offsetChanged(channel, value);
    updateMarkerDetails();
}

/// \brief Translate horizontal position (0..1) from main view to zoom view.
double DsoWidget::mainToZoom(double position) const {
    double m1 = scope->getMarker(0);
    double m2 = scope->getMarker(1);
    if (m1 > m2) std::swap(m1, m2);
    return ((position - 0.5) * DIVS_TIME - m1) / (m2 - m1);
}

/// \brief Translate horizontal position (0..1) from zoom view to main view.
double DsoWidget::zoomToMain(double position) const {
    double m1 = scope->getMarker(0);
    double m2 = scope->getMarker(1);
    if (m1 > m2) std::swap(m1, m2);
    return 0.5 + (m1 + position * (m2 - m1)) / DIVS_TIME;
}

/// \brief Handles signals affecting trigger position in the zoom view.
void DsoWidget::adaptTriggerPositionSlider() {
    double value = mainToZoom(scope->trigger.position);

    LevelSlider &slider = *zoomSliders.triggerPositionSlider;
    const QSignalBlocker blocker(slider);
    if (slider.minimum(0) <= value && value <= slider.maximum(0)) {
        slider.setEnabled(true);
        slider.setValue(0, value);
    } else {
        slider.setEnabled(false);
        if (value < slider.minimum(0)) {
            slider.setValue(0, slider.minimum(0));
        } else {
            slider.setValue(0, slider.maximum(0));
        }
    }
}

/// \brief Handles valueChanged signal from the triggerPosition slider.
/// \param index The index of the slider.
/// \param value The new triggerPosition in seconds relative to the first
/// sample.
void DsoWidget::updateTriggerPosition(int index, double value, bool mainView) {
    if (index != 0) return;

    if (mainView) {
        scope->trigger.position = value;
        adaptTriggerPositionSlider();
    } else {
        scope->trigger.position = zoomToMain(value);
        const QSignalBlocker blocker(mainSliders.triggerPositionSlider);
        mainSliders.triggerPositionSlider->setValue(index, scope->trigger.position);
    }

    updateTriggerDetails();
    updateMarkerDetails();

    emit triggerPositionChanged(scope->trigger.position * scope->horizontal.timebase * DIVS_TIME);
}

/// \brief Handles valueChanged signal from the trigger level slider.
/// \param channel The index of the slider.
/// \param value The new trigger level.
void DsoWidget::updateTriggerLevel(ChannelID channel, double value) {
    scope->voltage[channel].trigger = value;

    if (mainSliders.triggerLevelSlider->value(channel) != value) {
        const QSignalBlocker blocker(mainSliders.triggerLevelSlider);
        mainSliders.triggerLevelSlider->setValue(channel, value);
    }
    if (zoomSliders.triggerLevelSlider->value(channel) != value) {
        const QSignalBlocker blocker(zoomSliders.triggerLevelSlider);
        zoomSliders.triggerLevelSlider->setValue(channel, value);
    }

    updateTriggerDetails();

    emit triggerLevelChanged(channel, value);
}

/// \brief Handles valueChanged signal from the marker slider.
/// \param marker The index of the slider.
/// \param value The new marker position.
void DsoWidget::updateMarker(int marker, double value) {
    scope->setMarker(marker, value);
    adaptTriggerPositionSlider();
    updateMarkerDetails();
}
