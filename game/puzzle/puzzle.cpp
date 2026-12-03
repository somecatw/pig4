#include "puzzle.h"
#include "assetmanager.h"
#include "chess/chessart.h"
#include "chess/chesspuzzleview.h"
#include "elevator/elevatorart.h"
#include "elevator/elevatorpanelview.h"
#include "gameobject.h"
#include "password/passwordart.h"
#include "password/passwordkeypadview.h"
#include "puzzleart.h"
#include "puzzleui.h"
#include "lab/labpuzzle.h"
#include "lifesong/lifesongpuzzle.h"
#include "psw_pool/poolkeypadpuzzle.h"
#include "shardart.h"
#include "TV/tvart.h"

#include <QDebug>
#include <QRandomGenerator>
#include <QTimer>

Puzzle::Puzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : QObject(parent)
    , m_def(def)
    , m_sprite(sprite)
{
}

QString Puzzle::promptText() const
{
    if (!m_def.prompt.isEmpty())
        return m_def.prompt;
    if (!m_def.title.isEmpty())
        return QStringLiteral("查看") + m_def.title;
    return QStringLiteral("查看 ") + m_def.marker;
}

QString Puzzle::solvedNotice() const
{
    return m_def.solvedText.isEmpty()
        ? QStringLiteral("密码正确，门锁解除")
        : m_def.solvedText;
}

QString Puzzle::missingItemNotice() const
{
    if (!m_def.missingItemText.isEmpty())
        return m_def.missingItemText;
    return QStringLiteral("好像还需要别的东西。");
}

void Puzzle::finishPuzzle()
{
    if (m_solved)
        return;
    m_solved = true;
    emit puzzleSolved();
}

void Puzzle::applyWorldAppearance(MeshActor *)
{
}

void KeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;

    // 初始外观就是 KeypadPuzzleView 画出来的同一张图；打开界面后如果 2D
    // 外观变化，MainWindow 会把 view 的新截图通过 setWorldTexture 同步回来。
    setWorldTexture(keypadPuzzleImage());
}

void Puzzle::setWorldTexture(const QImage &image)
{
    if (m_sprite == nullptr || image.isNull())
        return;

    // 2D 截图通常是预乘 alpha；纹理采样按普通 ARGB 处理，统一转一下。
    const QImage normalized = image.convertToFormat(QImage::Format_ARGB32);

    auto &materials = assetManager.getMaterials();
    if (m_worldMaterialID >= 0 && m_worldMaterialID < int(materials.size())) {
        // 复用材质，避免每次 2D 状态变化都往 assetManager 里塞新材质。
        materials[m_worldMaterialID].img = normalized;
        materials[m_worldMaterialID].updateImage();
    } else {
        m_worldMaterialID = assetManager.addMaterial(normalized);
        if (m_worldMaterialID < 0)
            return;
    }

    auto &meshes = assetManager.getMeshes();
    if (m_sprite->meshID >= meshes.size())
        return;

    meshes[m_sprite->meshID].materialID = ushort(m_worldMaterialID);
    m_sprite->mesh.materialID = ushort(m_worldMaterialID);
}

PuzzleView *KeypadPuzzle::createKeypadView(QWidget *parent)
{
    return new KeypadPuzzleView(parent);
}

void KeypadPuzzle::onKeypadSolved(PuzzleView *)
{
    finishPuzzle();
}

QString KeypadPuzzle::keypadErrorText() const
{
    return m_def.errorText.isEmpty()
        ? QStringLiteral("没有反应……") : m_def.errorText;
}

PuzzleView *KeypadPuzzle::createView(QWidget *parent)
{
    PuzzleView *view = createKeypadView(parent);
    if (view == nullptr)
        return nullptr;
    m_input.clear();

    auto showFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(KeypadViewEvents::Feedback),
            {{QString::fromLatin1(KeypadViewEvents::Text), text},
             {QString::fromLatin1(KeypadViewEvents::DurationMs), 900}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, showFeedback](const PuzzleViewEvent &event) {
        if (m_solved
            || event.type != QLatin1String(KeypadViewEvents::Digit)) {
            return;
        }

        const int digit = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::Value)).toInt();
        if (digit < 1 || digit > 9)
            return;

        m_input += QString::number(digit);
        if (m_def.solution.isEmpty()) {
            // 当前 slice 的占位配置：还没写真正密码，任意按键都算启动。
            m_input.clear();
            onKeypadSolved(view);
            return;
        }

        // 不要逐位验证：只有输入完整长度后才判断对错，避免“第一位错就
        // 立刻失败”把密码空间暴露成若干次独立试探。
        if (m_input.size() < m_def.solution.size())
            return;

        const bool ok = m_input == m_def.solution;
        m_input.clear();
        if (ok)
            onKeypadSolved(view);
        else
            showFeedback(keypadErrorText());
    });

    return view;
}

namespace {

bool chessLine(const QVector<int> &board, int mark)
{
    static const int lines[8][3] = {
        {0, 1, 2}, {3, 4, 5}, {6, 7, 8},
        {0, 3, 6}, {1, 4, 7}, {2, 5, 8},
        {0, 4, 8}, {2, 4, 6},
    };
    for (const auto &line : lines) {
        if (board.value(line[0]) == mark
            && board.value(line[1]) == mark
            && board.value(line[2]) == mark) {
            return true;
        }
    }
    return false;
}

QImage passwordArtwork(const PuzzleDef &def, const QString &input)
{
    return passwordPanelImage(def.keys, qMax(1, def.columns), input,
                              def.clearKey, def.backspaceKey, def.submitKey);
}

bool sameActionKey(const QString &label, const QString &configured)
{
    // 精确匹配：密码键面可能同时有普通 c 和绿色清除键 C。
    return !configured.isEmpty() && label == configured;
}

QStringList elevatorFloors(const PuzzleDef &def)
{
    if (!def.floors.isEmpty())
        return def.floors;
    return {QStringLiteral("1F"), QStringLiteral("2F"), QStringLiteral("3F"),
            QStringLiteral("4F"), QStringLiteral("5F"), QStringLiteral("6F")};
}

QString elevatorCurrentFloor(const PuzzleDef &def)
{
    const QString prefix = QStringLiteral("elevator_panel_");
    if (def.marker.startsWith(prefix))
        return def.marker.mid(prefix.size());
    return {};
}

QImage elevatorArtwork(const PuzzleDef &def)
{
    return elevatorPanelImage(elevatorFloors(def), elevatorCurrentFloor(def));
}

} // namespace

void ChessPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(chessBoardImage(m_board));
}

PuzzleView *ChessPuzzle::createView(QWidget *parent)
{
    auto *view = new ChessPuzzleView(parent);
    m_view = view;

    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ChessViewEvents::Cell)) {
            bool ok = false;
            const int index = event.payload.value(
                QString::fromLatin1(ChessViewEvents::Index)).toInt(&ok);
            if (ok)
                handlePlayerMove(index);
        }
    });
    connect(view, &QObject::destroyed, this, [this, view] {
        if (m_view == view)
            m_view = nullptr;
    });

    refreshBoard();
    bool boardEmpty = true;
    for (int mark : m_board) {
        if (mark != Empty) {
            boardEmpty = false;
            break;
        }
    }
    showFeedback(m_playerTurn
                     ? (boardEmpty ? QStringLiteral("你执 X，先手")
                                   : QStringLiteral("继续，轮到你落子"))
                     : QStringLiteral("机关正在落子……"),
                 1600);
    return view;
}

bool ChessPuzzle::hasWinner(int mark) const
{
    return chessLine(m_board, mark);
}

bool ChessPuzzle::isFull() const
{
    for (int cell : m_board) {
        if (cell == Empty)
            return false;
    }
    return true;
}

int ChessPuzzle::findWinningMove(int mark) const
{
    QVector<int> board = m_board;
    for (int i = 0; i < board.size(); ++i) {
        if (board.at(i) != Empty)
            continue;
        board[i] = mark;
        const bool win = chessLine(board, mark);
        board[i] = Empty;
        if (win)
            return i;
    }
    return -1;
}

int ChessPuzzle::chooseAiMove() const
{
    // 设计文档：机关能赢就连，玩家下一步能赢就堵，否则随机落子，
    // 且随机候选排除中心。
    int move = findWinningMove(Ai);
    if (move >= 0)
        return move;
    move = findWinningMove(Player);
    if (move >= 0)
        return move;

    QVector<int> candidates;
    for (int i = 0; i < m_board.size(); ++i) {
        if (m_board.at(i) == Empty && i != 4)
            candidates.push_back(i);
    }
    if (candidates.isEmpty()) {
        for (int i = 0; i < m_board.size(); ++i) {
            if (m_board.at(i) == Empty)
                candidates.push_back(i);
        }
    }
    if (candidates.isEmpty())
        return -1;
    const int pick = QRandomGenerator::global()->bounded(int(candidates.size()));
    return candidates.at(pick);
}

void ChessPuzzle::handlePlayerMove(int index)
{
    if (m_solved || !m_playerTurn || m_aiPending)
        return;
    if (index < 0 || index >= m_board.size() || m_board.at(index) != Empty)
        return;

    m_board[index] = Player;
    m_playerTurn = false;
    refreshBoard();

    if (hasWinner(Player)) {
        finishPuzzle();
        return;
    }
    if (isFull()) {
        showFeedback(QStringLiteral("平局，重新开始。"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }

    m_aiPending = true;
    QTimer::singleShot(280, this, [this] {
        performAiMove();
    });
}

void ChessPuzzle::performAiMove()
{
    m_aiPending = false;
    if (m_solved || m_playerTurn)
        return;

    const int move = chooseAiMove();
    if (move < 0) {
        resetRound();
        return;
    }

    m_board[move] = Ai;
    refreshBoard();

    if (hasWinner(Ai)) {
        showFeedback(QStringLiteral("你输了……"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }
    if (isFull()) {
        showFeedback(QStringLiteral("平局，重新开始。"), 900);
        QTimer::singleShot(900, this, [this] {
            if (!m_solved)
                resetRound();
        });
        return;
    }

    m_playerTurn = true;
}

void ChessPuzzle::resetRound()
{
    if (m_solved)
        return;
    m_board.fill(Empty);
    m_playerTurn = true;
    m_aiPending = false;
    refreshBoard();
    showFeedback(QStringLiteral("你执 X，先手"), 1400);
}

void ChessPuzzle::refreshBoard()
{
    if (m_view != nullptr) {
        QVariantList values;
        values.reserve(m_board.size());
        for (int mark : m_board)
            values.push_back(mark);
        m_view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ChessViewEvents::SetBoard),
            {{QString::fromLatin1(ChessViewEvents::Board), values}}
        });
    }
    setWorldTexture(chessBoardImage(m_board));
}

void ChessPuzzle::showFeedback(const QString &text, int durationMs)
{
    if (m_view == nullptr)
        return;
    m_view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(ChessViewEvents::Feedback),
        {{QString::fromLatin1(ChessViewEvents::Text), text},
         {QString::fromLatin1(ChessViewEvents::DurationMs), durationMs}}
    });
}

TVPuzzle::TVPuzzle(const PuzzleDef &def, MeshActor *sprite, QObject *parent)
    : Puzzle(def, sprite, parent)
{
}

bool TVPuzzle::activateInWorld()
{
    if (m_snowTimer == nullptr) {
        m_snowTimer = new QTimer(this);
        m_snowTimer->setInterval(100);
        connect(m_snowTimer, &QTimer::timeout, this, [this] {
            m_seed = m_seed * 1664525u + 1013904223u;
            refreshWorldFrame();
        });
    }
    if (m_charTimer == nullptr) {
        m_charTimer = new QTimer(this);
        m_charTimer->setInterval(500);
        connect(m_charTimer, &QTimer::timeout, this, [this] {
            const QStringList chars = TVArt::tvSequenceCharacters();
            if (!chars.isEmpty())
                m_charIndex = (m_charIndex + 1) % chars.size();
            refreshWorldFrame();
        });
    }

    m_on = true;
    m_seed = 0x51a7c3u;
    m_charIndex = 0;
    refreshWorldFrame();
    m_snowTimer->start();
    m_charTimer->start();
    return true;
}

void TVPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(TVArt::tvOffImage());
}

void TVPuzzle::refreshWorldFrame()
{
    const QStringList chars = TVArt::tvSequenceCharacters();
    const QVector<int> positions = TVArt::tvSequencePositions();
    QString character;
    int position = 0;
    if (m_charIndex >= 0 && m_charIndex < chars.size()
        && m_charIndex < positions.size()) {
        character = chars.at(m_charIndex);
        position = positions.at(m_charIndex);
    }
    setWorldTexture(TVArt::tvCanvasImage(m_seed, character, position));
}

void PasswordKeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(passwordArtwork(m_def, QString()));
}

PuzzleView *PasswordKeypadPuzzle::createView(QWidget *parent)
{
    auto *view = new PasswordKeypadView(m_def.keys, qMax(1, m_def.columns),
                                        m_def.clearKey, m_def.backspaceKey,
                                        m_def.submitKey, parent);

    // 两个方向都用通用事件：view 只负责发“按了哪个键”和接收显示状态，
    // 不需要知道 PasswordKeypadPuzzle 是否存在。
    auto setViewInput = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(PasswordKeypadViewEvents::SetInput),
            {{QString::fromLatin1(PasswordKeypadViewEvents::Text), text}}
        });
    };
    auto showViewFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(PasswordKeypadViewEvents::Feedback),
            {{QString::fromLatin1(PasswordKeypadViewEvents::Text), text},
             {QString::fromLatin1(PasswordKeypadViewEvents::DurationMs), 900}}
        });
    };

    setViewInput(m_input);

    auto submitInput = [this, view, setViewInput, showViewFeedback] {
        if (m_def.solution.isEmpty()) {
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            finishPuzzle();
            return;
        }

        if (m_input.compare(m_def.solution, Qt::CaseInsensitive) == 0) {
            setViewInput(m_input);
            view->syncAppearance();
            finishPuzzle();
            return;
        }

        // 和数字键盘一样，只在输入完整长度后统一判定，不逐位泄露对错。
        m_input.clear();
        setViewInput(m_input);
        showViewFeedback(m_def.errorText.isEmpty()
                             ? QStringLiteral("没有反应……")
                             : m_def.errorText);
        view->syncAppearance();
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, submitInput, setViewInput](const PuzzleViewEvent &event) mutable {
        if (m_solved
            || event.type != QLatin1String(PasswordKeypadViewEvents::Key)) {
            return;
        }

        const QString label = event.payload.value(
            QString::fromLatin1(PasswordKeypadViewEvents::Label)).toString();
        if (label.isEmpty())
            return;

        if (sameActionKey(label, m_def.clearKey)) {
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            return;
        }
        if (sameActionKey(label, m_def.backspaceKey)) {
            if (!m_input.isEmpty())
                m_input.chop(1);
            setViewInput(m_input);
            view->syncAppearance();
            return;
        }
        if (sameActionKey(label, m_def.submitKey)) {
            submitInput();
            return;
        }

        if (m_def.solution.isEmpty()) {
            // 没配密码的占位机关：任意普通键都算启动，和 KeypadPuzzle 一致。
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            finishPuzzle();
            return;
        }

        // solution 的字符数就是密码位数；输满后忽略多余按键。
        if (m_input.size() >= m_def.solution.size())
            return;

        m_input += label;
        setViewInput(m_input);
        view->syncAppearance();

        if (m_def.submitKey.isEmpty()
            && m_input.size() >= m_def.solution.size()) {
            submitInput();
        }
    });

    return view;
}

void ElevatorPanelPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(elevatorArtwork(m_def));
}

PuzzleView *ElevatorPanelPuzzle::createView(QWidget *parent)
{
    auto *view = new ElevatorPanelView(parent);
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(ElevatorViewEvents::SetPanel),
        {{QString::fromLatin1(ElevatorViewEvents::Floors), elevatorFloors(m_def)},
         {QString::fromLatin1(ElevatorViewEvents::CurrentFloor),
          elevatorCurrentFloor(m_def)}}
    });

    connect(view, &PuzzleView::viewEvent, this,
            [this](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ElevatorViewEvents::Floor)) {
            emit floorSelected(event.payload.value(
                QString::fromLatin1(ElevatorViewEvents::FloorId)).toString());
            return;
        }
        if (event.type == QLatin1String(ElevatorViewEvents::OpenDoor))
            emit openDoorRequested();
    });
    return view;
}

void ElevatorCallPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(elevatorCallButtonImage());
}

ShardPinkPuzzle::ShardPinkPuzzle(const PuzzleDef &def, MeshActor *sprite,
                                 QObject *parent)
    : Puzzle(def, sprite, parent)
{
    if (!def.item.isEmpty())
        m_itemId = def.item;
    m_filled = def.filled;
}

PuzzleView *ShardPinkPuzzle::createView(QWidget *parent)
{
    auto *view = new ShardPinkPuzzleView(parent);

    auto sendState = [this, view] {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::SetState),
            {{QString::fromLatin1(ShardPinkViewEvents::Filled), m_filled},
             {QString::fromLatin1(ShardPinkViewEvents::ItemId), m_itemId}}
        });
    };
    auto sendFeedback = [view](const QString &text) {
        view->applyEvent(PuzzleViewEvent{
            QString::fromLatin1(ShardPinkViewEvents::Feedback),
            {{QString::fromLatin1(ShardPinkViewEvents::Text), text},
             {QString::fromLatin1(ShardPinkViewEvents::DurationMs), 1200}}
        });
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, sendFeedback](const PuzzleViewEvent &event) {
        if (event.type == QLatin1String(ShardPinkViewEvents::Take)) {
            if (!takeItem())
                sendFeedback(QStringLiteral("凹槽是空的。"));
            return;
        }
        if (event.type == QLatin1String(ShardPinkViewEvents::Drop)) {
            const QString id = event.payload.value(
                QString::fromLatin1(ShardPinkViewEvents::ItemId)).toString();
            if (!insertItem(id))
                sendFeedback(QStringLiteral("放不进去。"));
        }
    });

    // 持久状态归 puzzle；view 只接收状态快照并刷新显示。
    connect(this, &ShardPinkPuzzle::stateChanged, view, sendState);
    sendState();
    return view;
}

void ShardPinkPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(ShardArt::pinkPanelImage(m_filled));
}

bool ShardPinkPuzzle::takeItem()
{
    if (!m_filled || m_itemId.isEmpty())
        return false;
    m_filled = false;
    emit stateChanged();
    emit itemTaken(m_itemId);
    return true;
}

bool ShardPinkPuzzle::insertItem(const QString &id)
{
    if (m_filled || id != m_itemId)
        return false;
    m_filled = true;
    emit stateChanged();
    emit itemInserted(id);
    return true;
}

bool isPasswordKeypadKind(const QString &kind)
{
    return kind.compare(QStringLiteral("letter_keypad"), Qt::CaseInsensitive) == 0
        || kind.compare(QStringLiteral("password_keypad"), Qt::CaseInsensitive) == 0;
}

Puzzle *createPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    if (!def.interactive)
        return new CluePuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("keypad"), Qt::CaseInsensitive) == 0)
        return new KeypadPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("lab"), Qt::CaseInsensitive) == 0)
        return createLabPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("lifesong"), Qt::CaseInsensitive) == 0)
        return createLifesongPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("pool_keypad"), Qt::CaseInsensitive) == 0)
        return createPoolKeypadPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("chess"), Qt::CaseInsensitive) == 0)
        return new ChessPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("tv"), Qt::CaseInsensitive) == 0)
        return new TVPuzzle(def, sprite);
    if (isPasswordKeypadKind(def.kind))
        return new PasswordKeypadPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("elevator_panel"), Qt::CaseInsensitive) == 0)
        return new ElevatorPanelPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("elevator_call"), Qt::CaseInsensitive) == 0)
        return new ElevatorCallPuzzle(def, sprite);
    if (def.kind.compare(QStringLiteral("shard_pink"), Qt::CaseInsensitive) == 0)
        return new ShardPinkPuzzle(def, sprite);

    qWarning() << "unknown puzzle kind:" << def.kind << def.marker;
    return nullptr;
}
