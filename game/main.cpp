#include "mainwindow.h"

#include <QApplication>
#ifdef PIG4_FRAME_PROBE
#include "dev/frameprobe.h"
#endif

int main(int argc, char *argv[])
{
    pig4_detail::MainWindowLayoutGuard<unsigned(sizeof(MainWindow))>::check();
#ifdef Q_OS_ANDROID
    // Keep the desktop HUD usable on a high-density phone in landscape.
    qputenv("QT_SCALE_FACTOR", "0.5");
#endif
#ifdef PIG4_FRAME_PROBE
    qputenv("PIG4_SKIP_INTRO", "1");
    FrameProbe::Application a(argc, argv);
#else
    QApplication a(argc, argv);
#endif
    MainWindow w;
#if defined(PIG4_FRAME_PROBE) && defined(Q_OS_WIN)
    w.setAttribute(Qt::WA_ShowWithoutActivating);
#endif
#ifdef Q_OS_ANDROID
    w.showFullScreen();
#else
    w.show();
#endif
    return a.exec();
}
