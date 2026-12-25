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

AppSettings::AppSettings()
    : m_messageStyle(general().readEntry("MessageStyle", QString()) == "bubbles"_L1 ? u"bubbles"_s : u"flat"_s)
    , m_unreadStyle(general().readEntry("UnreadStyle", QString()) == "dot"_L1 ? u"dot"_s : u"count"_s)
{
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

int AppSettings::roomGrid() const
{
    return std::clamp(general().readEntry("RoomGrid", 1), 1, 4);
}

void AppSettings::setRoomGrid(int size)
{
    size = std::clamp(size, 1, 4);
    if (size == roomGrid()) {
        return;
    }
    KConfigGroup group = general();
    group.writeEntry("RoomGrid", size);
    group.sync();
    Q_EMIT roomGridChanged();
}

QString AppSettings::messageStyle() const
{
    return m_messageStyle;
}

void AppSettings::setMessageStyle(const QString &style)
{
    const QString known = style == "bubbles"_L1 ? u"bubbles"_s : u"flat"_s;
    if (known == m_messageStyle) {
        return;
    }
    m_messageStyle = known;
    KConfigGroup group = general();
    group.writeEntry("MessageStyle", known);
    group.sync();
    Q_EMIT messageStyleChanged();
}

QString AppSettings::unreadStyle() const
{
    return m_unreadStyle;
}

void AppSettings::setUnreadStyle(const QString &style)
{
    const QString known = style == "dot"_L1 ? u"dot"_s : u"count"_s;
    if (known == m_unreadStyle) {
        return;
    }
    m_unreadStyle = known;
    KConfigGroup group = general();
    group.writeEntry("UnreadStyle", known);
    group.sync();
    Q_EMIT unreadStyleChanged();
}

bool AppSettings::replaceEmoticons() const
{
    return general().readEntry("ReplaceEmoticons", true);
}

void AppSettings::setReplaceEmoticons(bool on)
{
    if (on == replaceEmoticons()) {
        return;
    }
    KConfigGroup group = general();
    group.writeEntry("ReplaceEmoticons", on);
    group.sync();
    Q_EMIT replaceEmoticonsChanged();
}
}
