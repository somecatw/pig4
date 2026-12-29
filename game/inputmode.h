#pragma once

#include <QtGlobal>

inline bool usesTouchControls()
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}
