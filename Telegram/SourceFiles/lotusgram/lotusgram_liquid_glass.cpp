/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_liquid_glass.h"

#include <QtWidgets/QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif // Q_OS_WIN

namespace LotusGram {

void ApplyLiquidGlass(QWidget *window, bool enabled) {
	if (!window) {
		return;
	}

	// Keep text and media opaque. Only the backdrop and surfaces are tinted.
	window->setWindowOpacity(1.0);

#ifdef Q_OS_WIN
	const auto hwnd = reinterpret_cast<HWND>(window->winId());
	if (!hwnd) {
		return;
	}
	// DWMWA_WINDOW_CORNER_PREFERENCE = 33 (2 = DWMWCP_ROUND, 0 = DEFAULT)
	const DWORD cornerPref = enabled ? 2 : 0;
	DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));

	// DWMWA_SYSTEMBACKDROP_TYPE = 38 (3 = DWMSBT_TRANSIENTWINDOW / Acrylic, 1 = NONE)
	const DWORD backdropType = enabled ? 3 : 1;
	DwmSetWindowAttribute(hwnd, 38, &backdropType, sizeof(backdropType));
#endif // Q_OS_WIN

	window->update();
}

} // namespace LotusGram
