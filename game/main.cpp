#include "mainwindow.h"
#include "inputmode.h"
#ifdef Q_OS_WASM
#include "widgetwindow.h"
#include <QFontDatabase>
#endif

#include <QApplication>
#ifdef Q_OS_WIN
#include <QIcon>
#endif
#ifdef PIG4_FRAME_PROBE
#include "dev/frameprobe.h"
#endif

int main(int argc, char *argv[])
{
    pig4_detail::MainWindowLayoutGuard<unsigned(sizeof(MainWindow))>::check();
    if (usesTouchControls()) {
        // Keep the desktop HUD usable on a high-density phone in landscape.
        qputenv("QT_SCALE_FACTOR", "0.5");
    }
#ifdef PIG4_FRAME_PROBE
    qputenv("PIG4_SKIP_INTRO", "1");
    FrameProbe::Application a(argc, argv);
#else
    QApplication a(argc, argv);
#endif
#ifdef Q_OS_WIN
    a.setWindowIcon(QIcon(QStringLiteral(":/pig4.ico")));
#endif
#ifdef Q_OS_WASM
    const int font = QFontDatabase::addApplicationFont("/assets/fonts/NotoSansSC.ttf");
    const auto families = QFontDatabase::applicationFontFamilies(font);
    if (!families.isEmpty()) {
        QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Han, families.first());
        a.setFont(QFont(families.first(), 10));
    }
#endif
    MainWindow w;
#if defined(PIG4_FRAME_PROBE) && defined(Q_OS_WIN)
    w.setAttribute(Qt::WA_ShowWithoutActivating);
#endif
#ifdef Q_OS_ANDROID
    w.showFullScreen();
#elif defined(Q_OS_WASM)
    w.setWindowFlag(Qt::FramelessWindowHint);
    if (qEnvironmentVariableIntValue("PIG4_GL")) {
        WidgetWindow window(w);
        w.setInputWindow(&window);
        window.showMaximized();
        return a.exec();
    }
    w.showMaximized();
#else
    w.show();
#endif
    return a.exec();
}
