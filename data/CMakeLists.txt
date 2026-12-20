# SPDX-License-Identifier: GPL-3.0-or-later
install(FILES ${KMUKS_APP_ID}.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES ${KMUKS_APP_ID}.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES icons/${KMUKS_APP_ID}.svg DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/scalable/apps)
install(FILES icons/${KMUKS_APP_ID}-256.png
    DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/256x256/apps
    RENAME ${KMUKS_APP_ID}.png
)
install(FILES kmuks.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
