#pragma once
#include <QString>
#include <functional>
#include <obs.h>
void registerMediaDock(const QString &bundle, const QString &managed);
void unregisterMediaDock();
class QWidget;
QWidget *createMediaDockWidget(const QString &bundle = {},
                               const QString &managed = {},
                               std::function<obs_source_t *()> editingScene = {},
                               std::function<bool()> outputActive = {});
