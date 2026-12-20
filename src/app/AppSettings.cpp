// SPDX-License-Identifier: GPL-3.0-or-later
#include "AppSettings.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace kmuks
{
namespace
{
KConfigGroup general()
{
    return KSharedConfig::openConfig()->group(u"General"_s);
}
}

AppSettings *AppSettings::instance()
{
    static AppSettings settings;
    return &settings;
}

bool AppSettings::closeToTray() const
{
    return general().readEntry("CloseToTray", true);
}

void AppSettings::setCloseToTray(bool on)
{
    if (on == closeToTray()) {
        return;
    }
    KConfigGroup group = general();
    group.writeEntry("CloseToTray", on);
    group.sync();
    Q_EMIT closeToTrayChanged();
}

int AppSettings::mediaCacheMiB() const
{
    return general().readEntry("MediaCacheMiB", 500);
}

void AppSettings::setMediaCacheMiB(int mib)
{
    mib = std::clamp(mib, 50, 20000);
    if (mib == mediaCacheMiB()) {
        return;
    }
    KConfigGroup group = general();
    group.writeEntry("MediaCacheMiB", mib);
    group.sync();
    Q_EMIT mediaCacheMiBChanged();
}

int AppSettings::avatarScale() const
{
    return general().readEntry("AvatarScale", 125);
}

void AppSettings::setAvatarScale(int percent)
{
    percent = std::clamp(percent, 75, 200);
    if (percent == avatarScale()) {
        return;
    }
    KConfigGroup group = general();
    group.writeEntry("AvatarScale", percent);
    group.sync();
    Q_EMIT avatarScaleChanged();
}
}
