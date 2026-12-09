#ifndef STORYUI_H
#define STORYUI_H

#include "overlayui.h"
#include "storycatalog.h"

class DialoguePanel;
class QPushButton;
class QTimer;
class StoryCgLayer;
class StoryPortraitLayer;

// 一个立绘槽位：speaker 用于匹配当前说话人高亮/指示，imageKey 对应 assets/chara 下的文件名（不含扩展名）。
struct StoryPortraitSpec
{
    QString speaker;
    QString imageKey;
};

// 第一版剧情界面：不运镜，只把 3D 场景留在原地，底部显示说话人和文本，
// 对话框上方显示角色立绘（单人/多人同屏、淡入淡出、说话人指示）。
// 点击/空格/F/回车推进；右上角“快进”会执行剩余的剧情命令后结束。
class StoryView : public OverlayContent
{
    Q_OBJECT
public:
    explicit StoryView(QWidget *parent = nullptr);

    void setPortraitDirectory(const QString &directory);
    void setPortraits(const QList<StoryPortraitSpec> &portraits);
    void clearPortraits(bool immediate = false);

    void setCgDirectory(const QString &directory);
    void showCg(const QString &name, const QString &transition = QString());
    void clearCg(bool immediate = false);

    void setScript(const StoryScript &script);
    void clearScript();

    bool isPlaying() const { return m_index >= 0 && !m_finished; }

public slots:
    void advance();
    void toggleFastForward();
    void fastForward();

signals:
    void storyFinished();
    // 命令在正常推进或快进经过该步骤时触发；未注册的命令由接收方 pass。
    void commandRequested(const StoryCommand &command, const QString &storyKey);

protected:
    bool handleContentKey(QKeyEvent *evt) override;
    bool blocksSidebar() const override { return true; }
    void mousePressEvent(QMouseEvent *evt) override;

private:
    StoryCgLayer *m_cgLayer = nullptr;
    StoryPortraitLayer *m_portraitLayer = nullptr;
    DialoguePanel *m_panel = nullptr;
    QPushButton *m_fastForwardButton = nullptr;

    QList<StoryStep> m_steps;
    QString m_storyKey;
    int m_index = -1;
    bool m_finished = false;
    bool m_fastForwarding = false;
    bool m_waitingForCg = false;

    QString m_currentSpeaker;
    QString m_currentFullText;
    int m_visibleChars = 0;
    QTimer *m_typeTimer = nullptr;
    QTimer *m_autoAdvanceTimer = nullptr;

    bool advanceToNextLine();
    void continueAfterCgFade();
    bool nextLineExists() const;
    void showCurrentLine();
    void stepTypewriter();
    void finishTypingCurrentLine();
    void setFastForwarding(bool enabled);
    void finishStory();
};

#endif // STORYUI_H
