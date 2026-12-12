#include "keypadpuzzle.h"
#include "keypadart.h"
#include "keypadview.h"

#include <QRandomGenerator>

KeypadPuzzle::KeypadPuzzle(const PuzzleDef &def, MeshActor *sprite,
                           QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_solution(def.config.value("solution").toString())
    , m_codeId(def.config.value("codeId").toString())
    , m_event(def.config.value("event").toString())
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("密码正确，门锁解除")))
    , m_errorText(def.config.value("errorText").toString())
    , m_prompt(def.config.value("prompt").toString(QStringLiteral("交互")))
{
}

QString KeypadPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

QString KeypadPuzzle::generateRandomPassword() const
{
    const int length = m_solution.isEmpty() ? 4 : m_solution.size();
    QString out;
    out.reserve(length);
    auto *rng = QRandomGenerator::global();
    for (int i = 0; i < length; ++i)
        out.append(QChar('1' + rng->bounded(9)));
    return out;
}

void KeypadPuzzle::applyDynamicPassword(const QString &password)
{
    if (!password.isEmpty())
        m_solution = password;
}

QJsonObject KeypadPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    return state;
}

bool KeypadPuzzle::restoreState(const QJsonObject &state, QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    if (state.contains(QStringLiteral("solution"))) {
        const QJsonValue solution = state.value(QStringLiteral("solution"));
        if (!solution.isString()) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("keypad solution 不是字符串。");
            return false;
        }
        m_solution = solution.toString();
    }
    return true;
}

void KeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(keypadPuzzleImage());
}

PuzzleView *KeypadPuzzle::createKeypadView(QWidget *parent)
{
    return new KeypadPuzzleView(parent);
}

void KeypadPuzzle::showKeypadFeedback(PuzzleView *view, const QString &text) const
{
    if (view == nullptr || text.isEmpty())
        return;
    view->applyEvent(PuzzleViewEvent{
        QString::fromLatin1(KeypadViewEvents::Feedback),
        {{QString::fromLatin1(KeypadViewEvents::Text), text},
         {QString::fromLatin1(KeypadViewEvents::DurationMs), 900}}
    });
}

void KeypadPuzzle::markKeypadCompleted()
{
    if (m_solved)
        return;
    m_solved = true;
    emit closeViewRequested();
    if (!m_event.isEmpty())
        emit eventPublished(m_event);
    if (!m_solvedText.isEmpty())
        emit noticeRequested(m_solvedText);
}

void KeypadPuzzle::onKeypadSolved(PuzzleView *)
{
    markKeypadCompleted();
}

PuzzleView *KeypadPuzzle::createView(QWidget *parent)
{
    PuzzleView *view = createKeypadView(parent);
    if (view == nullptr)
        return nullptr;
    m_input.clear();

    connect(view, &PuzzleView::viewEvent, this,
            [this, view](const PuzzleViewEvent &event) {
        if (m_solved
            || event.type != QLatin1String(KeypadViewEvents::Digit)) {
            return;
        }

        const int digit = event.payload.value(
            QString::fromLatin1(KeypadViewEvents::Value)).toInt();
        if (digit < 1 || digit > 9)
            return;

        m_input += QString::number(digit);
        if (m_solution.isEmpty()) {
            m_input.clear();
            onKeypadSolved(view);
            return;
        }

        // 只有输入完整长度后才统一判断对错，避免逐位泄露密码空间。
        if (m_input.size() < m_solution.size())
            return;

        const bool ok = m_input == m_solution;
        m_input.clear();
        if (ok) {
            onKeypadSolved(view);
        } else {
            showKeypadFeedback(view, keypadErrorText());
        }
    });

    return view;
}

Puzzle *createKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new KeypadPuzzle(def, sprite);
}
