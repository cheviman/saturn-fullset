/**
 *    Name:         folder_dialog.h
 *    Description:  The system's dialog to choose a folder (#1099).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners' ports/switch/nsp/folder_dialog.h, whose author gives it here under this repository's MIT licence.
 */
#ifndef MAKER_FOLDER_DIALOG_H
#define MAKER_FOLDER_DIALOG_H

#include <stddef.h>

enum
{
	FOLDER_CHOSEN = 1,
	FOLDER_CANCELLED = 0,
	FOLDER_NO_DIALOG = -1,    /* the system has none of the dialogs it knows */
	FOLDER_UNUSABLE = -2      /* a folder whose name the C library cannot open (on Windows, out of its code page) */
};

/* The dialog, over the window 'owner' (on Windows its HWND; NULL for none) and starting in 'start' (on
   Windows; NULL for the system's choice): the folder chosen, as fopen takes it, in 'folder'. It returns when
   the dialog is closed */
int folder_dialog(void *owner, const char *start, char *folder, size_t size);

#endif
