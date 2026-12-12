#include "passwordkeypadpuzzle.h"
#include "passwordart.h"
#include "passwordkeypadview.h"

#include "worldstate.h"

#include <QJsonArray>

namespace {

bool sameActionKey(const QString &label, const QString &configured)
{
    return !configured.isEmpty() && label == configured;
}

QStringList parseKeys(const QJsonObject &config)
{
    QStringList result;
    const QJsonArray keys = config.value("keys").toArray();
    for (const QJsonValue &v : keys) {
        const QString k = v.toString();
        if (!k.isEmpty())
            result.push_back(k);
    }
    return result;
}

} // namespace

PasswordKeypadPuzzle::PasswordKeypadPuzzle(const PuzzleDef &def,
                                           MeshActor *sprite,
                                           QObject *parent)
    : Puzzle(def, sprite, parent)
    , m_keys(parseKeys(def.config))
    , m_columns(qMax(1, def.config.value("columns").toInt(3)))
    , m_clearKey(def.config.value("clearKey").toString())
    , m_backspaceKey(def.config.value("backspaceKey").toString())
    , m_submitKey(def.config.value("submitKey").toString())
    , m_solution(def.config.value("solution").toString())
    , m_requireEvent(def.config.value("requireEvent").toString())
    , m_event(def.config.value("event").toString())
    , m_solvedText(def.config.value("solvedText").toString(
          QStringLiteral("密码正确，门锁解除")))
    , m_errorText(def.config.value("errorText").toString())
    , m_prompt(def.config.value("prompt").toString(
          QStringLiteral("输入密码")))
{
}

QString PasswordKeypadPuzzle::debugStateText() const
{
    return m_solved ? QStringLiteral("Solved") : QString();
}

QJsonObject PasswordKeypadPuzzle::saveState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("solved"), m_solved);
    if (!m_solution.isEmpty())
        state.insert(QStringLiteral("solution"), m_solution);
    return state;
}

bool PasswordKeypadPuzzle::restoreState(const QJsonObject &state,
                                        QString *errorMessage)
{
    if (errorMessage != nullptr)
        errorMessage->clear();
    m_solved = state.value(QStringLiteral("solved")).toBool(false);
    if (state.contains(QStringLiteral("solution"))) {
        const QJsonValue solution = state.value(QStringLiteral("solution"));
        if (!solution.isString()) {
            if (errorMessage != nullptr)
                *errorMessage = QStringLiteral("password solution 不是字符串。");
            return false;
        }
        m_solution = solution.toString();
    }
    return true;
}

void PasswordKeypadPuzzle::applyWorldAppearance(MeshActor *sprite)
{
    if (sprite == nullptr)
        return;
    setWorldTexture(passwordPanelImage(m_keys, m_columns, QString(),
                                       m_clearKey, m_backspaceKey,
                                       m_submitKey));
}

PuzzleView *PasswordKeypadPuzzle::createView(QWidget *parent)
{
    auto *view = new PasswordKeypadView(m_keys, m_columns, m_clearKey,
                                        m_backspaceKey, m_submitKey, parent);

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

    auto completeSolved = [this] {
        if (m_solved)
            return;
        m_solved = true;
        emit closeViewRequested();
        if (!m_event.isEmpty())
            emit eventPublished(m_event);
        if (!m_solvedText.isEmpty())
            emit noticeRequested(m_solvedText);
    };

    auto submitInput = [this, view, setViewInput, showViewFeedback, completeSolved] {
        if (m_solution.isEmpty()) {
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            completeSolved();
            return;
        }

        // 原版里这个密码器要先赢下扑克牌（re=true）才认 1860。
        const bool gateOpen = m_requireEvent.isEmpty()
            || (worldState() != nullptr
                && worldState()->hasFact(QStringLiteral("event.") + m_requireEvent));
        if (gateOpen && m_input.compare(m_solution, Qt::CaseInsensitive) == 0) {
            setViewInput(m_input);
            view->syncAppearance();
            completeSolved();
            return;
        }

        m_input.clear();
        setViewInput(m_input);
        if (!m_errorText.isEmpty())
            showViewFeedback(m_errorText);
        view->syncAppearance();
    };

    connect(view, &PuzzleView::viewEvent, this,
            [this, view, submitInput, setViewInput, completeSolved](
                const PuzzleViewEvent &event) mutable {
        if (m_solved
            || event.type != QLatin1String(PasswordKeypadViewEvents::Key)) {
            return;
        }

        const QString label = event.payload.value(
            QString::fromLatin1(PasswordKeypadViewEvents::Label)).toString();
        if (label.isEmpty())
            return;

        if (sameActionKey(label, m_clearKey)) {
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            return;
        }
        if (sameActionKey(label, m_backspaceKey)) {
            if (!m_input.isEmpty())
                m_input.chop(1);
            setViewInput(m_input);
            view->syncAppearance();
            return;
        }
        if (sameActionKey(label, m_submitKey)) {
            submitInput();
            return;
        }

        if (m_solution.isEmpty()) {
            m_input.clear();
            setViewInput(m_input);
            view->syncAppearance();
            completeSolved();
            return;
        }

        if (m_input.size() >= m_solution.size())
            return;

        m_input += label;
        setViewInput(m_input);
        view->syncAppearance();

        if (m_submitKey.isEmpty() && m_input.size() >= m_solution.size())
            submitInput();
    });

    return view;
}

bool isPasswordKeypadKind(const QString &kind)
{
    return kind.compare(QStringLiteral("letter_keypad"), Qt::CaseInsensitive) == 0
        || kind.compare(QStringLiteral("password_keypad"), Qt::CaseInsensitive) == 0;
}

QImage initialPasswordKeypadImage(const PuzzleDef &def)
{
    const QStringList keys = parseKeys(def.config);
    const int columns = qMax(1, def.config.value("columns").toInt(3));
    const QString clearKey = def.config.value("clearKey").toString();
    const QString backspaceKey = def.config.value("backspaceKey").toString();
    const QString submitKey = def.config.value("submitKey").toString();
    return passwordPanelImage(keys, columns, QString(),
                              clearKey, backspaceKey, submitKey);
}

Puzzle *createPasswordKeypadPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new PasswordKeypadPuzzle(def, sprite);
}
