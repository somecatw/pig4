#pragma once

#include <QtGlobal>

inline bool usesTouchControls()
{
#ifdef Q_OS_ANDROID
    return true;
#elif defined(Q_OS_WASM)
    static const bool touch = qEnvironmentVariableIntValue("PIG4_TOUCH") != 0;
    return touch;
#else
    return false;
#endif
}
