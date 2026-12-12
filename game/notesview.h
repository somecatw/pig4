#ifndef NOTESVIEW_H
#define NOTESVIEW_H

#include <QString>

#include "overlayui.h"

class QPlainTextEdit;
class QTimer;

// 纯文本笔记：槽位级文件，停止输入 500ms 自动保存，关闭时再存一次。
class NotesView : public OverlayContent
{
    Q_OBJECT
public:
    explicit NotesView(const QString &filePath, QWidget *parent = nullptr);
    ~NotesView() override;

    bool blocksSidebar() const override { return true; }
    int backdropOpacity() const override { return 150; }

    void overlayDeactivated() override;

protected:
    void showEvent(QShowEvent *evt) override;

private:
    void load();
    void saveNow();

    QString m_path;
    QPlainTextEdit *m_editor = nullptr;
    QTimer *m_saveTimer = nullptr;
    bool m_loaded = false;
};

#endif // NOTESVIEW_H
