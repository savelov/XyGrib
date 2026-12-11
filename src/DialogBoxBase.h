/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#ifndef DIALOGBOXBASE_H
#define DIALOGBOXBASE_H

#include <QDialog>
#include <QShowEvent>
#include <QGuiApplication>
#include <QWindow>

class DialogBoxBase  : public QDialog
{
	// will be used in the future, perhaps...
	public:
		DialogBoxBase (QWidget *parent=NULL)
			: QDialog (parent)
		{
			// On GNOME Wayland a dialog with a parent is a transient surface
			// that cannot be dragged. Promote it to a regular window, but
			// keep the QObject parent so Qt deletes it exactly once on exit
			// (constructing with a null parent made these top-level widgets
			// and they crashed in libc during shutdown).
			if (QGuiApplication::platformName().contains("wayland")) {
				setWindowFlags(Qt::Window
					| Qt::WindowTitleHint
					| Qt::WindowSystemMenuHint
					| Qt::WindowMinimizeButtonHint
					| Qt::WindowMaximizeButtonHint
					| Qt::WindowCloseButtonHint);
			}
		}

	protected:
		void showEvent(QShowEvent *event) override
		{
			QDialog::showEvent(event);
			// Drop the transient relationship so GNOME allows dragging,
			// without giving up the parent used for cleanup.
			if (QGuiApplication::platformName().contains("wayland")) {
				if (QWindow *w = windowHandle())
					w->setTransientParent(nullptr);
			}
		}
};




#endif
