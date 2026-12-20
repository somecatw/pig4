#ifndef STORYUI_H
#define STORYUI_H

#include "overlayui.h"
#include "storycatalog.h"
#include <QJsonObject>

class DialoguePanel;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QTimer;
class StoryBackgroundLayer;
class StoryCgLayer;
class StoryPortraitLayer;

// 一个立绘槽位：speaker 用于匹配当前说话人高亮/指示，imageKey 对应 assets/chara 下的文件名（不含扩展名）。
struct StoryPortraitSpec
{
    QString speaker;
    QString imageKey;
    qreal brightness = 1.0;
    QString overlay;
    bool mirrorX = false;
    QString tint;
};

// 第一版剧情界面：不运镜，只把 3D 场景留在原地，底部显示说话人和文本，
// 对话框上方显示角色立绘（单人/多人同屏、淡入淡出、说话人指示）。
// 点击/空格/F/回车推进，右下角绿色箭头或 Esc 切换 8 倍速快进。
class StoryView : public OverlayContent
{
    Q_OBJECT
public:
    explicit StoryView(QWidget *parent = nullptr);

    void setPortraitDirectory(const QString &directory);
    void setPortraits(const QList<StoryPortraitSpec> &portraits);
    void clearPortraits(bool immediate = false);

    void setCgDirectory(const QString &directory);
    void showCg(const QString &name, const QString &transition = {}, const QJsonObject &frame = {});
    void shake(qreal amplitude, int interval);
    void playCgSequence(const QString &name, int first, int last, bool waitForInput);
    void clearCg(bool immediate = false);

    // 常驻场景背景：在 CG/立绘层之下铺满视口，直到剧情结束或再次设置。
    void setBackground(const QString &name);
    void clearBackground();

    void setScript(const StoryScript &script);
    void clearScript();

    bool isPlaying() const { return m_index >= 0 && !m_finished; }

public slots:
    void advance();
    void toggleFastForward();
    void fastForward();

signals:
    void shakeOffsetChanged(qreal offset);
    void storyFinished();
    // 命令在正常推进或快进经过该步骤时触发；未注册的命令由接收方 pass。
    void commandRequested(const StoryCommand &command, const QString &storyKey);
    // select 命令等待玩家选择，快进也在这里停下。
    void choiceSelected(int index, const QString &option, const QString &storyKey);

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    bool blocksSidebar() const override { return true; }
    void mousePressEvent(QMouseEvent *evt) override;

private:
    StoryBackgroundLayer *m_backgroundLayer = nullptr;
    StoryCgLayer *m_cgLayer = nullptr;
    StoryPortraitLayer *m_portraitLayer = nullptr;
    DialoguePanel *m_panel = nullptr;
    QLabel *m_sequenceHint = nullptr;
    QPushButton *m_fastForwardButton = nullptr;
    QWidget *m_choiceLayer = nullptr;
    QHBoxLayout *m_choiceLayout = nullptr;
    QList<QPushButton *> m_choiceButtons;
    QStringList m_choiceOptions;
    bool m_waitingForChoice = false;

    QList<StoryStep> m_steps;
    QString m_storyKey;
    int m_index = -1;
    bool m_finished = false;
    bool m_fastForwarding = false;
    bool m_skipping = false;
    bool m_waitingForCg = false;
    enum class AfterCg { Hold, Advance, Prompt };
    AfterCg m_afterCg = AfterCg::Hold;

    QString m_currentSpeaker;
    QString m_currentFullText;
    int m_visibleChars = 0;
    QTimer *m_typeTimer = nullptr;
    QTimer *m_autoAdvanceTimer = nullptr;
    QTimer *m_shakeTimer = nullptr;
    int m_shakeStep = 0;
    qreal m_shakeAmplitude = 0;

    bool advanceToNextLine();
    void continueAfterCg();
    bool nextLineExists() const;
    void showCurrentLine();
    void stepTypewriter();
    void finishTypingCurrentLine();
    void setFastForwarding(bool enabled);
    void finishStory();
    void showChoice(const QStringList &options);
    void hideChoice();
    void chooseOption(int index);
};

#endif // STORYUI_H
