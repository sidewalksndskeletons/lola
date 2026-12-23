/* lola - menus, and moving windows with the mouse */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/keysym.h>
#include <X11/Xutil.h>
#include <X11/Xft/Xft.h>

#include "lola.h"

static Window menuwin, box[4];
static GC gc;
static XftFont *font;
static XftDraw *xd;
static XftColor text[2];	/* text color, and of the selected item */
static char *names;	/* program names in $PATH, one after another */
static char **progs;	/* the same names, sorted, for the exec menu */
static int nprogs;

#define MAXROWS 256	/* most programs the exec menu shows at once */

void
menusetup(void)
{
	XSetWindowAttributes wa = {
		.override_redirect = True, .save_under = True,
		.event_mask = ExposureMask,	/* to draw it again when covered */
	};
	int i;

	menuwin = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, CopyFromParent,
	                        InputOutput, CopyFromParent,
	                        CWOverrideRedirect | CWSaveUnder | CWEventMask,
	                        &wa);
	gc = XCreateGC(dpy, menuwin, 0, NULL);
	xd = XftDrawCreate(dpy, menuwin, DefaultVisual(dpy, scr),
	                   DefaultColormap(dpy, scr));
	/* the sweep box is 4 thin windows */
	for (i = 0; i < 4; i++)
		box[i] = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, CopyFromParent,
		                       InputOutput, CopyFromParent,
		                       CWOverrideRedirect, &wa);
}

static void
textcolor(XftColor *c, const char *name)
{
	Visual *vis = DefaultVisual(dpy, scr);
	Colormap cmap = DefaultColormap(dpy, scr);

	if (!XftColorAllocName(dpy, vis, cmap, name, c))
		XftColorAllocName(dpy, vis, cmap, "black", c);
}

/* font, colors or sizes changed */
void
menureload(void)
{
	XftFont *f;
	int i;

	for (i = 0; font && i < 2; i++)	/* no font yet: no colors yet */
		XftColorFree(dpy, DefaultVisual(dpy, scr),
		             DefaultColormap(dpy, scr), &text[i]);
	/* one font. letters it does not have show as boxes */
	if (!(f = XftFontOpenName(dpy, scr, conf.font))) {
		fprintf(stderr, "lola: cannot load font %s\n", conf.font);
		if (!font && !(f = XftFontOpenName(dpy, scr, "monospace")))
			die("cannot load any font");
	}
	if (f) {
		if (font)
			XftFontClose(dpy, font);
		font = f;
	}
	textcolor(&text[0], conf.colors[ColMenuFg]);
	textcolor(&text[1], conf.colors[ColMenuSelFg]);

	XSetWindowBorderWidth(dpy, menuwin, conf.menuborder);
	XSetWindowBorder(dpy, menuwin, colors[ColMenuBorder]);
	XSetWindowBackground(dpy, menuwin, colors[ColMenuBg]);
	for (i = 0; i < 4; i++)
		XSetWindowBackground(dpy, box[i], colors[ColActive]);
}

static int
textwidth(const char *s)
{
	XGlyphInfo g;

	XftTextExtentsUtf8(dpy, font, (const FcChar8 *)s, strlen(s), &g);
	return g.xOff;
}

/* a box of 4 thin windows. too small: no box */
static void
outline(Rect r)
{
	static int shown;
	int i, b = MAX(1, conf.borderwidth);

	if (r.w <= 2 * b || r.h <= 2 * b) {
		for (i = 0; i < 4; i++)
			XUnmapWindow(dpy, box[i]);
		shown = 0;
		return;
	}
	XMoveResizeWindow(dpy, box[0], r.x, r.y, r.w, b);
	XMoveResizeWindow(dpy, box[1], r.x, r.y + r.h - b, r.w, b);
	XMoveResizeWindow(dpy, box[2], r.x, r.y, b, r.h);
	XMoveResizeWindow(dpy, box[3], r.x + r.w - b, r.y, b, r.h);
	/* raise them once: raising them each time moves all 4 around */
	for (i = 0; !shown && i < 4; i++)
		XMapRaised(dpy, box[i]);
	shown = 1;
}

/* take the mouse, and the keyboard too, so esc can stop things */
static int
grab(int cursor)
{
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync,
	                 GrabModeAsync, None, cursors[cursor],
	                 CurrentTime) != GrabSuccess)
		return 0;
	XGrabKeyboard(dpy, root, True, GrabModeAsync, GrabModeAsync,
	              CurrentTime);
	return 1;
}

/*
 * give the mouse and keyboard back. if a button is still down,
 * wait for it to come up, so no window gets half a click.
 */
static void
ungrab(void)
{
	XEvent ev;
	int x, y;

	if (getptr(&x, &y) & (Button1Mask | Button2Mask | Button3Mask))
		XMaskEvent(dpy, ButtonReleaseMask, &ev);
	XUngrabKeyboard(dpy, CurrentTime);
	XUngrabPointer(dpy, CurrentTime);
}

static int
isesc(XEvent *ev)
{
	return ev->type == KeyPress && XLookupKeysym(&ev->xkey, 0) == XK_Escape;
}

/* the mouse wheel. it picks nothing and ends nothing.
 * 4 and 5 are up and down, 6 and 7 left and right */
static int
iswheel(XEvent *ev)
{
	return ev->xbutton.button >= Button4 && ev->xbutton.button <= 7;
}

/* height of one menu line */
static int
lineheight(void)
{
	return font->height + 2 * conf.menupad[1];
}

/* the line at x, y in a menu of n lines, or -1 */
static int
lineat(int x, int y, int w, int ih, int n)
{
	return x >= 0 && x < w && y >= 0 && y < n * ih ? y / ih : -1;
}

static void
drawmenu(const char **items, int n, int w, int ih, int hi, int center)
{
	int i, x;

	for (i = 0; i < n; i++) {
		XSetForeground(dpy, gc, colors[i == hi ? ColMenuSelBg : ColMenuBg]);
		XFillRectangle(dpy, menuwin, gc, 0, i * ih, w, ih);
		x = center ? (w - textwidth(items[i])) / 2 : conf.menupad[0];
		XftDrawStringUtf8(xd, &text[i == hi], font, x,
		                  i * ih + (ih - font->height) / 2 + font->ascent,
		                  (const FcChar8 *)items[i], strlen(items[i]));
	}
}

/*
 * show a menu to the bottom right of the pointer.
 * "menuselect click": the menu stays open, click an item to pick it.
 * "menuselect release": letting go of the button picks the item
 * under the pointer. either way, letting go outside the menu or
 * esc closes it. returns the item, or -1.
 */
int
menu(const char **items, int n)
{
	XEvent ev;
	Rect m;
	int i, x, y, w = 0, px, py, hi, drawn = -2, ready = 0, done = 0;
	int ih = lineheight(), b = conf.menuborder;

	if (n <= 0)
		return -1;
	/* not under the pointer. no room? then left of it, or above */
	getptr(&px, &py);
	m = monat(px, py);
	/* only what fits on the screen */
	n = MIN(n, MAX(1, (m.h - 2 * b) / ih));
	for (i = 0; i < n; i++)
		w = MAX(w, textwidth(items[i]));
	w += 2 * conf.menupad[0];
	x = px + 1;
	y = py + 1;
	if (x + w + 2 * b > m.x + m.w)
		x = px - w - 2 * b;
	if (y + n * ih + 2 * b > m.y + m.h)
		y = py - n * ih - 2 * b;
	x = MAX(m.x, MIN(x, m.x + m.w - w - 2 * b));
	y = MAX(m.y, MIN(y, m.y + m.h - n * ih - 2 * b));
	XMoveResizeWindow(dpy, menuwin, x, y, w, n * ih);
	XMapRaised(dpy, menuwin);
	if (!grab(CurNormal)) {
		XUnmapWindow(dpy, menuwin);
		return -1;
	}
	x += b;
	y += b;
	for (;;) {
		hi = lineat(px - x, py - y, w, ih, n);
		if (done)
			break;
		/* the mouse moves a lot: draw only when the pick changes */
		if (hi != drawn)
			drawmenu(items, n, w, ih, hi, 1);
		drawn = hi;
		XMaskEvent(dpy, MOUSEMASK | ExposureMask | KeyPressMask, &ev);
		if (ev.type == Expose) {
			drawn = -2;	/* draw it all again */
		} else if (isesc(&ev)) {
			hi = -1;
			break;
		} else if (ev.type == MotionNotify) {
			px = ev.xmotion.x_root;
			py = ev.xmotion.y_root;
		} else if (ev.type == ButtonPress || ev.type == ButtonRelease) {
			if (iswheel(&ev))
				continue;
			px = ev.xbutton.x_root;
			py = ev.xbutton.y_root;
			if (ev.type == ButtonPress)
				ready = 1;
			else if (ready || conf.menurelease)
				done = 1;	/* pick what is under the pointer */
		}
	}
	XUnmapWindow(dpy, menuwin);
	ungrab();
	return hi;
}

/* take the mouse and wait for a button to go down. 0: esc, let go */
static int
waitpress(int cursor, XEvent *ev)
{
	if (!grab(cursor))
		return 0;
	for (;;) {
		XMaskEvent(dpy, MOUSEMASK | KeyPressMask, ev);
		if (isesc(ev)) {
			ungrab();
			return 0;
		}
		if (ev->type == ButtonPress && !iswheel(ev))
			return 1;
	}
}

/*
 * wait until the pointer moves or a button goes up or down, and put
 * where the pointer is in x and y. motion that comes faster than
 * "dragrate" times a second is skipped. returns the event type,
 * or KeyPress when esc was pressed.
 */
static int
nextdrag(int *x, int *y)
{
	static Time last;
	XEvent ev;

	for (;;) {
		XMaskEvent(dpy, MOUSEMASK | KeyPressMask, &ev);
		if (ev.type == KeyPress) {
			if (isesc(&ev))
				return KeyPress;
		} else if (ev.type != MotionNotify) {
			if (iswheel(&ev))
				continue;
			*x = ev.xbutton.x_root;
			*y = ev.xbutton.y_root;
			return ev.type;
		} else if (ev.xmotion.time - last >= 1000UL / conf.dragrate) {
			last = ev.xmotion.time;
			*x = ev.xmotion.x_root;
			*y = ev.xmotion.y_root;
			return MotionNotify;
		}
	}
}

/* drag out a box */
static int
sweep(Rect *r)
{
	XEvent ev;
	int x0, y0, x, y, type = MotionNotify;

	if (!waitpress(CurSweep, &ev))
		return 0;
	x0 = x = ev.xbutton.x_root;
	y0 = y = ev.xbutton.y_root;
	for (;;) {
		r->x = MIN(x0, x);
		r->y = MIN(y0, y);
		r->w = abs(x - x0);
		r->h = abs(y - y0);
		if (type == ButtonRelease || type == KeyPress)
			break;
		outline(*r);
		type = nextdrag(&x, &y);
	}
	outline((Rect){ 0, 0, 0, 0 });	/* hide it */
	ungrab();
	return type == ButtonRelease && r->w >= MINSIZE && r->h >= MINSIZE;
}

/* press a button on a window. returns with the button still down */
static Client *
pick(void)
{
	XEvent ev;
	Client *c;

	if (!waitpress(CurTarget, &ev))
		return NULL;
	ptrx = ev.xbutton.x_root;
	ptry = ev.xbutton.y_root;
	if ((c = wintoclient(ev.xbutton.subwindow)))
		return c;
	ungrab();
	return NULL;
}

/*
 * move or resize a window's box with the pointer, from ptrx, ptry.
 * dir is like in EWMH: 0 top left, 1 top, 2 top right, 3 right,
 * 4 bottom right, 5 bottom, 6 bottom left, 7 left, 8 move.
 * warp puts the pointer on the bottom right corner first.
 * ends when a button goes up (or down, when started from a key).
 */
void
drag(Client *c, int dir, int warp)
{
	static const int edges[9][4] = {	/* left top right bottom */
		{ 1, 1, 0, 0 }, { 0, 1, 0, 0 }, { 0, 1, 1, 0 }, { 0, 0, 1, 0 },
		{ 0, 0, 1, 1 }, { 0, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 0 },
		{ 0, 0, 0, 0 },	/* move: no edge, the whole box */
	};
	const int *e;
	Rect o, r;
	int px = ptrx, py = ptry, x, y, dx, dy, type;

	if (!c || c->fullscreen || !visible(c) || dir < 0 || dir > 8 ||
	    !grab(dir == 8 ? CurMove : CurResize))
		return;
	e = edges[dir];
	geom(c, &o);
	r = o;
	if (warp) {
		XWarpPointer(dpy, None, root, 0, 0, 0, 0, o.x + o.w - 1,
		             o.y + o.h - 1);
		/* the edge of the screen can stop it before the corner */
		getptr(&px, &py);
	}
	for (;;) {
		outline(r);
		if ((type = nextdrag(&x, &y)) == KeyPress)
			break;
		dx = x - px;
		dy = y - py;
		r = o;
		if (dir == 8) {
			r.x += dx;
			r.y += dy;
		}
		if (e[0]) {
			r.x += MIN(dx, o.w - MINSIZE);
			r.w = o.x + o.w - r.x;
		}
		if (e[1]) {
			r.y += MIN(dy, o.h - MINSIZE);
			r.h = o.y + o.h - r.y;
		}
		if (e[2])
			r.w = MAX(MINSIZE, o.w + dx);
		if (e[3])
			r.h = MAX(MINSIZE, o.h + dy);
		if (type != MotionNotify)
			break;
	}
	outline((Rect){ 0, 0, 0, 0 });	/* hide it */
	ungrab();
	if (type == KeyPress)
		return;	/* esc: the window stays as it was */
	/* a click that does not move keeps it maximized */
	if (memcmp(&r, &o, sizeof(r))) {
		fitsize(c, &r);
		if (e[0])	/* the other edge stays where it is */
			r.x = o.x + o.w - r.w;
		if (e[1])
			r.y = o.y + o.h - r.h;
		moveto(c, r);
	}
	activate(c);
}

/* the rio menu: New Resize Move Delete Hide, then hidden windows */
void
riomenu(void)
{
	const char *items[MAXITEMS] = {
		"New", "Resize", "Move", "Delete", "Hide"
	};
	char titles[MAXITEMS][NAMELEN];
	Client *c, *hid[MAXITEMS];
	Rect r;
	int i, n = 5;

	for (c = clients; c && n < MAXITEMS; c = c->next) {
		if (!c->hidden)
			continue;
		getname(c->win, titles[n], NAMELEN);
		items[n] = titles[n];
		hid[n++] = c;
	}
	if ((i = menu(items, n)) < 0)
		return;
	if (i >= 5) {
		activate(hid[i]);
	} else if (i == 0) {	/* New */
		if (sweep(&r)) {
			pending = r;
			pendingtime = time(NULL);
			spawn(conf.terminal);
		}
	} else if ((c = pick())) {	/* the rest start with a click */
		if (i == 2 && !c->fullscreen) {	/* Move */
			drag(c, 8, 0);
			return;
		}
		ungrab();	/* drag() does not move a fullscreen one */
		if (i == 1 && sweep(&r)) {	/* Resize */
			moveto(c, r);
			activate(c);
		} else if (i == 3) {	/* Delete */
			closeclient(c);
		} else if (i == 4) {	/* Hide */
			hide(c);
		}
	}
}

/* every window that is not hidden, on every desktop */
void
winmenu(void)
{
	char titles[MAXITEMS][NAMELEN];
	const char *items[MAXITEMS], *desk;
	Client *c, *list[MAXITEMS];
	char name[NAMELEN - 16];	/* room for the desktop in front */
	int i, n = 0;

	for (c = clients; c && n < MAXITEMS; c = c->next) {
		if (c->hidden)	/* those are in the rio menu */
			continue;
		getname(c->win, name, sizeof(name));
		desk = c->desk == STICKY ? "*" : deskname(c->desk);
		snprintf(titles[n], NAMELEN, "%s  %s", desk, name);
		items[n] = titles[n];
		list[n++] = c;
	}
	if ((i = menu(items, n)) < 0)
		return;
	activate(list[i]);
}

/* the commands from the config */
void
appmenu(void)
{
	const char *items[MAXCMDS];
	int i;

	for (i = 0; i < conf.ncmds; i++)
		items[i] = conf.cmds[i].name;
	if ((i = menu(items, conf.ncmds)) < 0)
		return;
	spawn(conf.cmds[i].cmd);
}

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* is this file in the directory with descriptor dir a program? */
static int
isprog(int dir, const char *name)
{
	struct stat st;

	return name[0] != '.' && !fstatat(dir, name, &st, 0) &&
	       S_ISREG(st.st_mode) && !faccessat(dir, name, X_OK, 0);
}

/*
 * find all programs in $PATH and sort them. the names go into one
 * big buffer, so this needs a few allocations, not thousands.
 */
static void
loadprogs(void)
{
	struct dirent *e;
	char *path, *dir, *p, *s;
	size_t len = 0, size = 0, n;
	DIR *d;
	int i, j;

	if (!getenv("PATH") || !(path = strdup(getenv("PATH"))))
		return;
	for (dir = strtok(path, ":"); dir; dir = strtok(NULL, ":")) {
		if (!(d = opendir(dir)))
			continue;
		while ((e = readdir(d))) {
			if (!isprog(dirfd(d), e->d_name))
				continue;
			n = strlen(e->d_name) + 1;
			if (len + n > size) {
				if (!(p = realloc(names, 2 * size + 4096)))
					break;
				names = p;
				size = 2 * size + 4096;
			}
			memcpy(names + len, e->d_name, n);
			len += n;
			nprogs++;
		}
		closedir(d);
	}
	free(path);
	if (nprogs == 0 || !(progs = malloc(nprogs * sizeof(*progs)))) {
		nprogs = 0;
		return;
	}
	for (i = 0, s = names; i < nprogs; i++, s += strlen(s) + 1)
		progs[i] = s;
	qsort(progs, nprogs, sizeof(*progs), cmpstr);
	/* a program can be in two places, keep one */
	for (i = j = 0; i < nprogs; i++)
		if (j == 0 || strcmp(progs[i], progs[j - 1]))
			progs[j++] = progs[i];
	nprogs = j;
}

static void
freeprogs(void)
{
	free(names);
	free(progs);
	names = NULL;
	progs = NULL;
	nprogs = 0;
}

/*
 * like cwm's menu-exec: type the start of a program name.
 * up and down (or the mouse) pick one, tab fills in what all the
 * matches start with, return or a click runs it. with no match,
 * return runs what you typed, so you can add arguments.
 * ctrl-u clears, ctrl-a shows all programs, esc closes.
 */
void
execmenu(void)
{
	const char *items[MAXROWS + 1];
	char typed[256] = "", line[300], buf[8];
	KeySym ks, base;
	XEvent ev;
	Rect m;
	int i, k, len, first, count, rows, shown, top = 0, sel = 0;
	int sx, sy, x, y, w, ctrl, alt, all = 0, ready = 0, run = 0, mouse;
	int ih = lineheight(), b = conf.menuborder;

	if (XGrabKeyboard(dpy, root, True, GrabModeAsync, GrabModeAsync,
	                  CurrentTime) != GrabSuccess)
		return;
	mouse = grab(CurNormal);	/* the mouse works too, if we get it */
	loadprogs();
	getptr(&sx, &sy);
	m = monat(sx, sy);
	rows = MAX(1, MIN(MAXROWS, (m.h - 2 * b) / ih - 1));
	for (;;) {
		/* the list is sorted, so the matches are next to each other */
		len = strlen(typed);
		for (first = 0; first < nprogs &&
		     strncmp(progs[first], typed, len) < 0; first++)
			;
		for (count = 0; first + count < nprogs &&
		     !strncmp(progs[first + count], typed, len); count++)
			;
		if (len == 0 && !all)
			count = 0;	/* like cwm: nothing until you type */

		/* scroll so the picked one can be seen */
		sel = MAX(0, MIN(sel, count - 1));
		if (sel < top)
			top = sel;
		if (sel >= top + rows)
			top = sel - rows + 1;
		top = MAX(0, MIN(top, count - rows));
		shown = MIN(rows, count - top);

		snprintf(line, sizeof(line), "exec\xc2\xbb%s\xc2\xab", typed); /* » « */
		items[0] = line;
		for (i = 0; i < shown; i++)
			items[i + 1] = progs[first + top + i];
		w = 0;
		for (i = 0; i <= shown; i++)
			w = MAX(w, textwidth(items[i]));
		w += 2 * conf.menupad[0];
		x = MAX(m.x, MIN(sx, m.x + m.w - w - 2 * b));
		y = MAX(m.y, MIN(sy, m.y + m.h - (shown + 1) * ih - 2 * b));
		XMoveResizeWindow(dpy, menuwin, x, y, w, (shown + 1) * ih);
		XMapRaised(dpy, menuwin);
		drawmenu(items, shown + 1, w, ih, count ? sel - top + 1 : -1, 0);

		/* the mouse moves a lot: draw only when it is on another line.
		 * motion and button events keep x_root and y_root
		 * in the same place, so xbutton works for both */
		do {
			XMaskEvent(dpy, KeyPressMask | MOUSEMASK | ExposureMask, &ev);
			if (ev.type == Expose)
				break;
			/* a program let go of the mouse. Take it, or this click
			 * stays unanswered and everything freezes */
			if (!mouse)
				mouse = grab(CurNormal);
			i = lineat(ev.xbutton.x_root - x - b,
			           ev.xbutton.y_root - y - b, w, ih, shown + 1);
		} while (ev.type == MotionNotify && (i <= 0 || top + i - 1 == sel));
		if (ev.type == Expose)
			continue;	/* the loop draws it again */
		if (ev.type != KeyPress) {
			if (ev.type != MotionNotify && iswheel(&ev)) {
				if (ev.type == ButtonPress && ev.xbutton.button == Button4)
					sel--;
				else if (ev.type == ButtonPress && ev.xbutton.button == Button5)
					sel++;
				continue;
			}
			if (i > 0)	/* 0 is the typed line */
				sel = top + i - 1;
			if (ev.type == ButtonPress) {
				ready = 1;
			} else if (ev.type == ButtonRelease && ready) {
				run = i > 0;	/* a click outside closes the menu */
				break;
			}
			continue;
		}

		k = XLookupString(&ev.xkey, buf, sizeof(buf), &ks, NULL);
		base = XLookupKeysym(&ev.xkey, 0);
		ctrl = ev.xkey.state & ControlMask;
		alt = ev.xkey.state & Mod1Mask;
		if (ks == XK_Escape || (ctrl && base == XK_bracketleft)) {
			break;
		} else if (ks == XK_Return || ks == XK_KP_Enter) {
			run = 1;
			break;
		} else if (ks == XK_Up || (ctrl && base == XK_r) ||
		           (alt && base == XK_k)) {
			sel = sel > 0 ? sel - 1 : count - 1;
		} else if (ks == XK_Down || (ctrl && base == XK_s) ||
		           (alt && base == XK_j)) {
			sel = sel < count - 1 ? sel + 1 : 0;
		} else if (ks == XK_Tab && count > 0) {
			/* fill in what all the matches start with */
			snprintf(typed, sizeof(typed), "%s", progs[first]);
			for (i = 1; i < count; i++) {
				for (k = 0; typed[k] && typed[k] == progs[first + i][k]; k++)
					;
				typed[k] = '\0';
			}
		} else if (ks == XK_BackSpace || (ctrl && base == XK_h)) {
			if (len > 0)
				typed[len - 1] = '\0';
			sel = 0;
		} else if (ctrl && base == XK_u) {
			typed[0] = '\0';
			sel = 0;
		} else if (ctrl && base == XK_a) {
			all = !all;
		} else if (!ctrl && !alt && k == 1 && buf[0] >= ' ' &&
		           buf[0] <= '~' && len < (int)sizeof(typed) - 1) {
			typed[len] = buf[0];
			typed[len + 1] = '\0';
			sel = 0;
		}
	}
	XUnmapWindow(dpy, menuwin);
	/* another program has the mouse: do not wait for its buttons */
	if (mouse)
		ungrab();
	else
		XUngrabKeyboard(dpy, CurrentTime);
	if (run)
		spawn(count > 0 ? progs[first + sel] : typed);
	freeprogs();
}
