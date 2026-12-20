#ifndef TVCODE_H
#define TVCODE_H

#include <QString>
#include <algorithm>

// 电视显示的格号就是泳池柜的按键顺序，两处都用 1..9。
namespace TVCode {
inline const QString Normal = QStringLiteral("591274638");
inline const QString HiddenId = QStringLiteral("tv_hidden_code");
inline constexpr int FixedDigits = 4;

inline bool isHidden(const QString &code)
{
    return code.size() == Normal.size() && code != Normal
        && code.startsWith(Normal.left(FixedDigits))
        && std::is_permutation(code.cbegin() + FixedDigits, code.cend(),
                               Normal.cbegin() + FixedDigits);
}
}

#endif // TVCODE_H
