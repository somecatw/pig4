#pragma once

#include <QWidget>

class DialogueBar;
class PlayerController;
class Stage3D;

// Read the window's complete touch sequence before QWidget splits it by target.
class TouchControls final : public QWidget
{
    Q_OBJECT
public:
    TouchControls(Stage3D *stage, PlayerController &player, DialogueBar *dialogue);
    bool handleWindowEvent(QEvent *event);
    void cancel();

signals:
    void interactRequested();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void releaseContacts();
    Stage3D *stage;
    PlayerController &player;
    DialogueBar *dialogue;
    bool ownsGesture = false;
    int stickId = -1, lookId = -1, jumpId = -1, actionId = -1;
    QPointF stick;
    QPoint lastLook;
};
