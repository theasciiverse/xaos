/*
 *     XaoS, a fast portable realtime fractal zoomer
 *
 * The Notcurses driver's own menus, dialogs, file picker and help, drawn
 * on a notcurses plane above the picture (nc_gui.c).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef NC_GUI_H
#define NC_GUI_H
#include <notcurses/notcurses.h>

struct gui_driver;
extern const struct gui_driver nc_gui_driver;

/* mouse events as the driver hands them over */
#define NCG_MOVE 0              /* no button held */
#define NCG_PRESS 1
#define NCG_DRAG 2              /* moved with a button held */
#define NCG_RELEASE 3
#define NCG_WHEELUP 4
#define NCG_WHEELDOWN 5

void ncgui_start (struct notcurses *nc);
void ncgui_stop (void);
/* a new plane above the picture, after a resize or a blitter change */
void ncgui_setplane (struct ncplane *plane, int rows, int cols);
/* rows the menu bar keeps at the top: 1 while it is on, else 0; the
   picture gets the rest */
int ncgui_barrows (void);
void ncgui_setbar (int on);
/* something that takes all input is shown: menus, a dialog, help */
int ncgui_modal (void);
/* the menu bar or anything else is on screen */
int ncgui_visible (void);
/* key and mouse events; 1 when taken, so XaoS does not see them */
int ncgui_key (uint32_t id, const ncinput * ni);
int ncgui_mouse (int kind, int button, int col, int row);
/* milliseconds until the next timer (hover delays), or -1 */
int ncgui_timeout (void);
void ncgui_tick (void);
/* redraws the plane if anything changed; 1 if it did */
int ncgui_draw (int force);

/* from ui_nc.c: the picture's colour under a cell (screen rows) */
void nc_picture_rgb (int col, int row, unsigned *r, unsigned *g, unsigned *b);
/* the picture is drawn with Sixel or Kitty graphics */
int nc_picture_pixels (void);
#endif
