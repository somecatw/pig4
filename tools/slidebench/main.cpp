// Qt Widgets slide benchmark. No scene, asset streaming or game timer.
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QWidget>
#ifdef Q_OS_WASM
#include "widgetwindow.h"
#include <QHBoxLayout>
#include <QPaintEngine>
#include <QPushButton>
#include <emscripten.h>
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace {
enum class Probe { Off, Raster, GL, RawGL };
enum Mode { Fill, Blit, Nearest, Smooth, Fade, SmoothFade, Type, Spin, CachedSpin, Count };
constexpr int warmup = 700, duration = 2600;
const std::array<QString, Count> names = {
    "纯色填充", "原尺寸贴图", "最近邻缩放", "平滑缩放", "原尺寸交叉淡化",
    "平滑缩放 + 淡化", "逐字显示", "标题旋转 + 平滑缩放", "标题旋转 + 预缩放"
};
const QColor paper("#f5f1df"), accent("#97ecd9"), ink("#0d1626");
QFont face(int size, bool bold = false) {
    QFont font = QApplication::font();
    font.setPixelSize(size);
    font.setBold(bold);
    return font;
}

QPixmap landscape(bool dusk) {
    QPixmap image(1920, 1080);
    QPainter p(&image);
    p.setWindow(0, 0, 1280, 720);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0, 0, 0, 630);
    sky.setColorAt(0, QColor(dusk ? "#351e51" : "#122347"));
    sky.setColorAt(.62, QColor(dusk ? "#df675d" : "#368c9f"));
    sky.setColorAt(1, QColor(dusk ? "#ffcf85" : "#96ead6"));
    p.fillRect(0, 0, 1280, 720, sky);
    p.setPen(Qt::NoPen);
    p.setBrush(paper);
    for (int i = 0; i < 140; ++i) {
        double r = i % 7 == 0 ? 1.5 : .75;
        p.drawEllipse(QPointF(i * 131 % 1280, (i * i * 37) % 298), r, r);
    }
    const QPointF sun(dusk ? 830 : 949, dusk ? 372 : 268);
    p.setBrush(QColor(dusk ? "#ffd195" : "#d5ffec"));
    p.drawEllipse(sun, 118, 118);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 240, 80), 1));
    for (int r : {136, 166, 218}) p.drawEllipse(sun, r, r);
    for (int k = 0; k < 6; ++k) {
        QPolygonF ridge;
        ridge << QPointF(0,720);
        for (int x = 0; x <= 1280; x += 8) {
            double f = .005 * x + k * 1.3 + int(dusk);
            ridge << QPointF(x, 405 + 53*k + 63*std::sin(f) + 19*std::sin(3.5*f)
                                   + 10*std::sin(11*f) + 5*std::cos(41*f));
        }
        ridge << QPointF(1280,720);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(12, 19, 45, 56 + 36*k));
        p.drawPolygon(ridge);
    }
    p.setPen(paper);
    p.setFont(face(18, true));
    p.drawText(76, 108, dusk ? "02    /    AFTERGLOW" : "01    /    DAYBREAK");
    p.setFont(face(80, true));
    p.drawText(70, 226, dusk ? "日落以后" : "破晓之前");
    p.setFont(face(23));
    p.drawText(78, 283, dusk ? "最后一缕光越过山脊。" : "远处的群山，从夜色中浮现。");
    return image;
}

QPixmap emblem() {
    QPixmap pix(640,640);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(accent, 5));
    p.drawEllipse(48,48,544,544);
    p.drawEllipse(65,65,510,510);
    p.setPen(paper);
    p.setFont(face(100,true));
    p.drawText(pix.rect(), Qt::AlignCenter, "山 影");
    p.setFont(face(28));
    p.drawText(0,395,640,65,Qt::AlignCenter,"F I E L D    N O T E S");
    return pix;
}

struct Row {
    int paints = 0, requests = 0;
    double paintMs = 0, requestMs = 0, last = 0;
    std::vector<double> gaps;
    double fps() const {
        return gaps.empty() ? 0 : gaps.size() * 1000. / std::accumulate(gaps.begin(), gaps.end(), 0.);
    }
    double p95() const {
        auto copy = gaps;
        if (copy.empty()) return 0;
        std::sort(copy.begin(), copy.end());
        return copy[size_t(std::ceil(copy.size() * .95)) - 1];
    }
    QStringList values() const {
        if (!paints) return {"—","—","—","—"};
        return {QString::number(fps(),'f',1), QString::number(paintMs / paints,'f',2),
                requests ? QString::number(requestMs / requests,'f',2) : QStringLiteral("—"),
                QString::number(p95(),'f',2)};
    }
};

#ifdef Q_OS_WASM
// Exercise child painting at a non-zero offset, layout, styles and mouse grabs.
class Controls final : public QWidget {
public:
    explicit Controls(QWidget *parent) : QWidget(parent) {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(12, 8, 12, 8);
        auto *button = new QPushButton("点按测试  0", this);
        button->setFixedSize(136, 34);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(
            "QPushButton { color:#97ecd9; background:transparent; border:1px solid #97ecd9;"
            " border-radius:6px; font-size:15px }"
            "QPushButton:hover { background:#274960 }"
            "QPushButton:pressed { background:#97ecd9; color:#0d1626 }");
        row->addWidget(button);
        connect(button, &QPushButton::clicked, this, [button, n=0]() mutable {
            button->setText(QString("点按测试  %1").arg(++n));
            qInfo() << "BUTTON" << n;
        });
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const int engine = p.paintEngine()->type();
        if (engine != lastEngine) {
            lastEngine = engine;
            qInfo() << "CHILD ENGINE" << engine;
        }
        p.fillRect(rect(), QColor(13, 22, 38, 175));
    }
private:
    int lastEngine = -1;
};
#endif

class Deck final : public QWidget {
    QPixmap dawn = landscape(false), dusk = landscape(true), logo = emblem();
    QPixmap cachedA, cachedB, cachedLogo, caption;
    QTimer timer;
    QElapsedTimer clock;
    std::array<Row, Count> rows;
    int current = Count;
    bool single = false;
#ifdef Q_OS_WASM
    int lastEngine = -1;
    bool measured = false;
#endif
    Probe probe = Probe::Off;
    bool usesGL() const { return probe == Probe::GL || probe == Probe::RawGL; }
    QRect mark;
    double now() const { return clock.nsecsElapsed() / 1e6; }
    void select(int mode, bool once) {
        current = mode;
        single = once;
        if (current == Count) {
            timer.stop();
            qInfo().noquote() << "SLIDES DONE";
            if (QCoreApplication::arguments().contains("--auto")) QCoreApplication::quit();
            update();
            return;
        }
        rows[current] = {};
        caption = QPixmap(490,40);
        caption.fill(Qt::transparent);
        QPainter p(&caption);
        p.setFont(face(17,true));
        p.setPen(accent);
        p.drawText(caption.rect(), Qt::AlignVCenter,
                   QString("0%1   /   0%2       %3").arg(current+1).arg(int(Count)).arg(names[current]));
        p.end();
        clock.restart();
        timer.start();
        update();
    }
    void restart() {
        if (size().isEmpty()) return;
        const auto dpr = devicePixelRatioF();
        auto prepare = [dpr](const QPixmap &source, QSize target) {
            auto pix = source.scaled(target * dpr, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            pix.setDevicePixelRatio(dpr);
            return pix;
        };
        int side = qRound(std::min(height() * .56, width() * .45));
        mark = QRect((width()-side)/2, (height()-side)/2, side, side);
        cachedA = prepare(dawn, size());
        cachedB = prepare(dusk, size());
        cachedLogo = prepare(logo, mark.size());
        rows = {};
        qInfo().noquote() << "SLIDES" << QSysInfo::currentCpuArchitecture() << qVersion()
                          << size() << "DPR" << dpr;
        select(0, false);
    }
    void tick() {
        if (current == Count) return;
        if (clock.elapsed() >= warmup + duration && rows[current].paints >= 2) {
            const auto &row = rows[current];
            qInfo().noquote() << "SLIDE" << current+1 << row.values().join(" ")
                              << "samples" << row.paints << row.requests;
            select(single ? int(Count) : current+1, single);
        } else {
            update();
        }
    }
    void drawSlide(QPainter &p, double t) {
        const double mix = .5 - .5*std::cos(t*.004);
        const bool smooth = current == Smooth || current == SmoothFade || current == Spin;
        p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
        if (current == Fill) p.fillRect(rect(), ink);
        else if (smooth || current == Nearest) p.drawPixmap(rect(), dawn);
        else p.drawPixmap(0,0,cachedA);
        if (current == Fade || current == SmoothFade) {
            p.setOpacity(mix);
            if (smooth) p.drawPixmap(rect(), dusk);
            else p.drawPixmap(0,0,cachedB);
            p.setOpacity(1);
        } else if (current == Type) {
            const QString text = QStringLiteral("在山间等一个日出。星星一颗颗熄灭，天色从深蓝渐渐转向青绿。");
            p.fillRect(0,height()*2/3,width(),height()/3,QColor(8,14,30,192));
            p.setPen(paper);
            p.setFont(face(23));
            p.drawText(48,height()*2/3+65,text.left(int(t/35) % (text.size()+12)));
        } else if (current == Spin || current == CachedSpin) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.translate(QRectF(mark).center());
            p.rotate(t*.018);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(4,10,27,215));
            p.drawRect(QRectF(-mark.width()*.5,-mark.height()*.5,mark.width(),mark.height()));
            p.restore();
            if (smooth) p.drawPixmap(mark, logo);
            else p.drawPixmap(mark.topLeft(),cachedLogo);
        }
        p.fillRect(0,height()-64,width(),64,ink);
        p.drawPixmap(36,height()-52,caption);
        p.fillRect(0,height()-4,qRound(width()*std::min(1.,t/(warmup+duration))),4,accent);
    }
    void summary(QPainter &p) {
        p.fillRect(rect(), ink);
        p.scale(width()/1280.,height()/720.);
        p.setPen(paper);
        p.setFont(face(34,true));
        p.drawText(60,70,"幻灯放映   /   测试结果");
        p.setPen(accent);
        p.setFont(face(18));
        const int right = probe == Probe::Off ? 1215 : 1280 - qRound(196 * 1280. / width());
        const QString backend = probe == Probe::GL ? "GL     " : probe == Probe::RawGL ? "GL raw     "
                              : probe == Probe::Raster ? "Raster     " : "";
        p.drawText(QRect(425,34,right-425,44), Qt::AlignVCenter | Qt::AlignRight,
                   backend + QString("Qt %1     %2     %3 × %4     DPR %5")
                    .arg(QString::fromLatin1(qVersion()), QSysInfo::currentCpuArchitecture())
                    .arg(width()).arg(height()).arg(devicePixelRatioF()));
        auto line = [&p](int y, const QString &label, const QStringList &values) {
            p.drawText(78,y,label);
            for (int j=0; j<4; ++j)
                p.drawText(QRect(400+j*198,y-24,191,30), Qt::AlignRight | Qt::AlignVCenter,values[j]);
        };
        line(127,"绘制方式", {"重绘 / 秒","绘制 ms",usesGL() ? "整树 ms" : "更新 ms","间隔 P95 ms"});
        for (int i=0; i<Count; ++i) {
            if (i%2 == 0) p.fillRect(60,148+i*50,1160,50,QColor("#162539"));
            p.setPen(paper);
            p.setFont(face(20));
            line(180+i*50,"0"+QString::number(i+1)+"     "+names[i],rows[i].values());
        }
        p.setPen(accent);
        p.setFont(face(18));
        p.drawText(60,642,"空格  重测全部         数字键 1–9 或点击表格  单项重测");
        p.setPen(QColor("#b3c2d7"));
        p.drawText(60,680, usesGL()
            ? "整树耗时包含子控件绘制，按 CPU 提交计时。重绘次数按根控件 paintEvent 统计。"
            : "更新包含绘制。重绘次数按 paintEvent 统计，间隔为相邻两次绘制的起始时间差。");
    }
public:
#ifdef Q_OS_WASM
    void enableProbe(Probe mode) {
        probe = mode;
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->addWidget(new Controls(this), 0, Qt::AlignRight | Qt::AlignTop);
    }
    void frameMeasured(double ms) {
        if (!measured || current == Count) return;
        measured = false;
        rows[current].requestMs += ms;
        ++rows[current].requests;
    }
#endif
    Deck() {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setWindowTitle(QStringLiteral("幻灯放映 · Qt Widgets"));
        timer.setInterval(16);
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer,&QTimer::timeout,this,&Deck::tick);
    }
protected:
    void resizeEvent(QResizeEvent *) override { restart(); }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Space) restart();
        else if (e->key()>=Qt::Key_1 && e->key()<=Qt::Key_9) select(e->key()-Qt::Key_1,true);
        else QWidget::keyPressEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (current != Count) return;
        int y = int(e->position().y()*720/height());
        if (y>=148 && y<148+50*Count) select((y-148)/50,true);
        else if (y>=600) restart();
    }
    bool event(QEvent *e) override {
        if (e->type()!=QEvent::UpdateRequest || current==Count || usesGL()) return QWidget::event(e);
        const int mode = current;
        Row &row = rows[mode];
        const int before = row.paints;
        const double start = now();
        const bool result = QWidget::event(e);
        if (current==mode && row.paints>before) {
            row.requestMs += now()-start;
            ++row.requests;
        }
        return result;
    }
    void paintEvent(QPaintEvent *) override {
        if (current==Count) {
            QPainter p(this);
            summary(p);
            return;
        }
        const double start = now();
        {
            QPainter p(this);
#ifdef Q_OS_WASM
            if (probe != Probe::Off) {
                const int engine = p.paintEngine()->type();
                if (engine != lastEngine) {
                    lastEngine = engine;
                    qInfo() << "ROOT ENGINE" << engine;
                }
            }
#endif
            drawSlide(p,start);
        }
        const double cost = now()-start;
        if (start<warmup) return;
        auto &row = rows[current];
#ifdef Q_OS_WASM
        measured = true;
#endif
        if (row.paints++) row.gaps.push_back(start-row.last);
        row.last = start;
        row.paintMs += cost;
    }
};
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
#ifdef Q_OS_WASM
    const QString path = "/slides.ttf";
#else
    const QString path = QCoreApplication::applicationDirPath()+"/slides.ttf";
#endif
    const auto fonts = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(path));
    if (fonts.isEmpty()) qFatal("Could not load slides.ttf");
    app.setFont(QFont(fonts.first()));
    Deck deck;
#ifdef Q_OS_WASM
    deck.setWindowFlag(Qt::FramelessWindowHint);
    const Probe mode = static_cast<Probe>(EM_ASM_INT({
        const value = new URLSearchParams(location.search).get('gl');
        return value === '0' ? 1 : value === '1' ? 2 : value === 'raw' ? 3 : 0;
    }));
    if (mode != Probe::Off) deck.enableProbe(mode);
    if (mode == Probe::GL || mode == Probe::RawGL) {
        WidgetWindow window(deck);
        window.frameMeasured = [&deck](double ms) { deck.frameMeasured(ms); };
        window.showMaximized();
        return app.exec();
    }
    deck.showMaximized();
#else
    deck.resize(1280,720);
    if (app.arguments().contains("--auto")) {
        deck.setAttribute(Qt::WA_ShowWithoutActivating);
        deck.move(-4000,-4000);
    }
    deck.show();
#endif
    return app.exec();
}
