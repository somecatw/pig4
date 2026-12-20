#include "eyechart.h"

#include "clockart.h"
#include "eyechartview.h"
#include "itemicons.h"

#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>

namespace {
// 顺序与 _34_Clock.room / tt 一致。每个位置保存字的线段数，1–9 各一次。
// 引擎使用 alpha test，用接近背景合成后的墨色表现原作不同的透明度。
struct Clue {
    const char *marker;
    QRgb color;
    const char *word;
};
constexpr Clue clues[] = {
    {"char_pool",    0xffb9c6c9, "SWIM"},
    {"char_kitchen", 0xffb7b2a9, "COOK"},
    {"char_sofa",    0xffceb797, "SOFA"},
    {"char_4n",      0xffc4bcad, "DARK"},
    {"chara_403",    0xffcab99f, "BEAR"},
    {"char_death",   0xffd3bcb7, "DEAD"},
    {"char_wood",    0xffd0c7b8, "WOOD"},
    {"char_iron",    0xffb2b2af, "IRON"},
    {"char_bath",    0xffb2b2b2, "BATH"},
};

// _34_Clock 的第四只钟用第 24 个字母，文字仍写 12:00 PM。
struct LobbyClock {
    const char *marker;
    int hour;
};
constexpr LobbyClock clocks[] = {
    {"lobby_C1", 1}, {"lobby_C2", 2}, {"lobby_C3", 6}, {"lobby_C4", 24}
};
const QString chartId = QStringLiteral("eyechart");
const QString panelId = QStringLiteral("puzzle_eyechart");

bool fourDigits(const QString &s)
{
    return s.size() == 4 && std::all_of(s.begin(), s.end(),
        [](QChar ch) { return ch >= '0' && ch <= '9'; });
}

class EyeChartPuzzle final : public Puzzle
{
public:
    EyeChartPuzzle(const PuzzleDef &def, MeshActor *sprite) : Puzzle(def, sprite)
    {
        randomize();
    }

    bool targetableAt(const QString &marker) const override
    {
        if (marker == panelId)
            return true;
        for (const auto &clock : clocks)
            if (marker == clock.marker)
                return true;
        return false;
    }

    QString promptAt(const QString &marker, const QString &) const override
    {
        if (marker == panelId)
            return QStringLiteral("交互");
        return targetableAt(marker) ? QStringLiteral("查看时钟") : QString();
    }

    void interactAt(const QString &marker, const QString &) override
    {
        for (const auto &clock : clocks) {
            if (marker == clock.marker) {
                const QChar zone('A' + (m_start + clock.hour - 1) % 24);
                const QString time = clock.hour == 24 ? QStringLiteral("12:00 PM")
                    : QStringLiteral("%1:00 AM").arg(clock.hour);
                emit noticeRequested(QStringLiteral("%1 时区 %2").arg(zone).arg(time), 3300);
                return;
            }
        }
        if (marker == panelId && m_solved)
            emit noticeRequested(QStringLiteral("门锁已解除。"));
        else if (marker == panelId)
            emit openViewRequested(marker);
    }

    PuzzleView *createView(QWidget *parent, const QString &marker) override
    {
        if (marker != panelId || m_solved)
            return nullptr;
        auto *view = new EyeChartView(parent);
        connect(view, &PuzzleView::viewEvent, this, [this, view](const PuzzleViewEvent &event) {
            if (m_solved)
                return;
            if (event.type == "increment") {
                const int i = event.payload.value("index", -1).toInt();
                if (i < 0 || i >= 4)
                    return;
                m_digits[i] = QChar('0' + (m_digits.at(i).digitValue() + 1) % 10);
            } else if (event.type == "submit") {
                m_solved = m_digits == m_answer;
                emit noticeRequested(m_solved ? QStringLiteral("门锁解除。")
                                              : QStringLiteral("密码错误。"));
                if (m_solved)
                    emit eventPublished("puzzle_eyechart.solved");
            } else {
                return;
            }
            view->showPanel(m_digits, m_solved);
        });
        view->showPanel(m_digits, m_solved);
        return view;
    }

    void refreshWorldState() override
    {
        for (const auto &clock : clocks)
            setWorldTexture(clock.marker, ClockArt::clockFace(clock.hour % 12, 0));
        setWorldTexture(chartId, EyeChartArt::chart(directions()));
        setWorldTexture(panelId, EyeChartArt::panel(m_digits, m_solved));

        // 元件 808 第 2–10 帧，一、八、川、六、工、土、天、王、正。
        const QImage sheet = ItemIcons::imageIcon("eyechart_glyphs.png");
        if (sheet.isNull()) {
            qWarning() << "missing eye chart glyphs";
            return;
        }
        const int side = sheet.width() / 3;
        for (int i = 0; i < int(std::size(clues)); ++i) {
            const int frame = m_glyphs.at(i).digitValue() - 1;
            QImage glyph = sheet.copy(frame % 3 * side, frame / 3 * side, side, side);
            QPainter painter(&glyph);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(glyph.rect(), QColor::fromRgb(clues[i].color));
            painter.end();
            setWorldTexture(clues[i].marker, glyph);
        }
    }

    QJsonObject saveState() const override
    {
        return {{"glyphs", m_glyphs}, {"start", m_start}, {"answer", m_answer},
                {"digits", m_digits}, {"solved", m_solved}};
    }

    bool restoreState(const QJsonObject &state, QString *error) override
    {
        if (state.isEmpty()) {
            randomize();
            return true;
        }
        const QString glyphs = state.value("glyphs").toString();
        QString sorted = glyphs;
        std::sort(sorted.begin(), sorted.end());
        if (sorted != "123456789") {
            if (error)
                *error = QStringLiteral("视力表汉字排列无效。");
            return false;
        }
        if (state.size() == 1 && state.contains("glyphs")) {
            // 只有九个汉字的旧档保留已看到的字。
            randomize(glyphs);
            return true;
        }
        const int start = state.value("start").toInt(-1);
        const QString answer = state.value("answer").toString();
        const QString digits = state.value("digits").toString();
        const bool solved = state.value("solved").toBool();
        QString ordered = answer;
        std::sort(ordered.begin(), ordered.end());
        if (start < 0 || start >= 24 || !fourDigits(answer) || answer.contains('0')
            || std::adjacent_find(ordered.begin(), ordered.end()) != ordered.end()
            || !fourDigits(digits) || !state.value("solved").isBool() || (solved && digits != answer)) {
            if (error)
                *error = QStringLiteral("时钟谜题存档状态无效。");
            return false;
        }
        m_glyphs = glyphs;
        m_start = start;
        m_answer = answer;
        m_digits = digits;
        m_solved = solved;
        return true;
    }

private:
    void randomize(const QString &glyphs = {})
    {
        auto &rng = *QRandomGenerator::global();
        m_glyphs = glyphs;
        if (m_glyphs.isEmpty()) {
            m_glyphs = QStringLiteral("123456789");
            std::shuffle(m_glyphs.begin(), m_glyphs.end(), rng);
        }
        m_start = rng.bounded(24);
        m_answer = m_glyphs;
        std::shuffle(m_answer.begin(), m_answer.end(), rng);
        m_answer.truncate(4);
        m_digits = QStringLiteral("0000");
        m_solved = false;
    }

    EyeChartArt::Directions directions() const
    {
        // 密码数字定位房间，房间的四字母单词占一行。起始字母对应 1 点。
        EyeChartArt::Directions result;
        int i = 0;
        for (QChar digit : m_answer) {
            const char *word = clues[m_glyphs.indexOf(digit)].word;
            for (int j = 0; j < 4; ++j)
                result[i++] = (word[j] - 'A' - m_start + 24 + 1) % 12;
        }
        return result;
    }

    QString m_glyphs;
    int m_start = 0;
    QString m_answer;
    QString m_digits;
    bool m_solved = false;
};
}

QImage initialEyeChartImage(const QString &marker)
{
    QImage image(marker == chartId ? QSize(16, 35) : QSize(4, 4), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    return image;
}

Puzzle *createEyeChartPuzzle(const PuzzleDef &def, MeshActor *sprite)
{
    return new EyeChartPuzzle(def, sprite);
}
