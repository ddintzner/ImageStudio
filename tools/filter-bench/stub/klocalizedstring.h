#pragma once
#include <QString>
inline QString i18n(const char *s) { return QString::fromUtf8(s); }
template<class... A> inline QString i18n(const char *s, A...) { return QString::fromUtf8(s); }
