#ifndef OPTIONSUI_H
#define OPTIONSUI_H

#include "overlayui.h"
#ifdef Q_OS_ANDROID
#include "cpuaffinityplan.h"
#endif

struct GameSettings;
class QCheckBox;
class QComboBox;
class QPushButton;
class QLabel;
class QSlider;

// 原作风格的“选项”叠层界面：黑底白框 + 绿色标题。
// 存档/读档统一走时间线，这里只保留入口和 3D 设置。
class OptionsOverlay : public OverlayContent
{
    Q_OBJECT
public:
    explicit OptionsOverlay(GameSettings &settings, QWidget *parent = nullptr);
    void overlayDeactivated() override;
    void setDebugInfoChecked(bool enabled);
#ifdef Q_OS_ANDROID
    void setCpuMode(CpuMode mode);
#endif

signals:
    void timelineRequested();
    void quitRequested();
    void sensitivityChanged(double sensitivity);
    void fpsLimitChanged(int fpsLimit);
    void renderThreadsChanged(int count);
    void debugInfoChanged(bool enabled);
#ifdef Q_OS_ANDROID
    void cpuModeChanged(CpuMode mode);
#endif

protected:
    bool blocksSidebar() const override { return true; }
    int backdropOpacity() const override { return 90; }

private:
    GameSettings &m_settings;
    QCheckBox *m_debugCheck = nullptr;
    QSlider *m_sensitivitySlider = nullptr;
    QLabel *m_sensitivityValue = nullptr;
    QComboBox *m_fpsCombo = nullptr;
#ifdef Q_OS_ANDROID
    QPushButton *m_cpuButton = nullptr;
    CpuMode m_cpuMode = CpuMode::System;
#endif
};

#endif // OPTIONSUI_H
