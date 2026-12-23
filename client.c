/* lola - windows: open, close, focus, move, hide, desktops, bars */
#include <X11/Xutil.h>
#include <stdlib.h>

#include "lola.h"

Client *clients, *sel;
int curdesk, lastdesk;

/* bars and docks: no border, no focus, in front of other windows */
static Window docks[MAXDOCKS];
static int ndocks;

Client *
wintoclient(Window w)
{
	Client *c;

	for (c = clients; c; c = c->next)
		if (c->win == w)
			return c;
	return NULL;
}

static int
shownon(Client *c, int desk)
{
	return !c->hidden && (c->desk == desk || c->desk == STICKY);
}

int
visible(Client *c)
{
	return shownon(c, curdesk);
}

/* how wide its border is */
int
border(Client *c)
{
	return c->fullscreen ? 0 : conf.borderwidth;
}

/* the ICCCM WM_STATE: shown, hidden or gone */
static void
setstate(Client *c, long state)
{
	long data[] = { state, None };

	setprop(c->win, atom[WMState], atom[WMState], data, 2);
}

/* outer size, border included */
void
geom(Client *c, Rect *r)
{
	Window dw;
	unsigned int w, h, bw, d;

	if (!XGetGeometry(dpy, c->win, &dw, &r->x, &r->y, &w, &h, &bw, &d)) {
		r->x = r->y = 0;
		w = h = 100;
		bw = 0;
	}
	r->w = w + 2 * bw;
	r->h = h + 2 * bw;
}

static Rect
clientmon(Client *c)
{
	Rect r;

	geom(c, &r);
	return monat(r.x + r.w / 2, r.y + r.h / 2);
}

/*
 * a monitor, without the gaps. lola does not ask bars how much
 * space they need: "gap" in the config keeps it free.
 */
Rect
workarea(Rect m)
{
	m.x += conf.gap[2];
	m.y += conf.gap[0];
	m.w = MAX(MINSIZE, m.w - conf.gap[2] - conf.gap[3]);
	m.h = MAX(MINSIZE, m.h - conf.gap[0] - conf.gap[1]);
	return m;
}

static void
adddock(Window w)
{
	int i;

	for (i = 0; i < ndocks; i++)
		if (docks[i] == w)
			return;
	if (ndocks < MAXDOCKS)
		docks[ndocks++] = w;
}

void
deldock(Window w)
{
	int i;

	for (i = 0; i < ndocks; i++)
		if (docks[i] == w) {
			docks[i] = docks[--ndocks];
			return;
		}
}

/* make r (outer size) fit the size hints of a window */
void
fitsize(Client *c, Rect *r)
{
	XSizeHints h;
	long supplied;
	int b = 2 * conf.borderwidth;

	if (!XGetWMNormalHints(dpy, c->win, &h, &supplied))
		return;
	if (h.flags & PMinSize) {
		r->w = MAX(r->w - b, h.min_width) + b;
		r->h = MAX(r->h - b, h.min_height) + b;
	}
	if ((h.flags & PMaxSize) && h.max_width > 0 && h.max_height > 0) {
		r->w = MIN(r->w - b, h.max_width) + b;
		r->h = MIN(r->h - b, h.max_height) + b;
	}
}

/* put a window at r (outer size), keeping its size hints */
static void
place(Client *c, Rect r)
{
	int b = 2 * border(c);

	if (!c->fullscreen)
		fitsize(c, &r);
	XMoveResizeWindow(dpy, c->win, r.x, r.y, MAX(1, r.w - b),
	                  MAX(1, r.h - b));
}

/* a move asked for by the user. it ends maximize */
void
moveto(Client *c, Rect r)
{
	if (c->fullscreen)
		return;
	c->maxv = c->maxh = 0;
	place(c, r);
	ewmhstate(c);
}

void
setborder(Client *c)
{
	int col = c == sel ? ColActive : c->urgent ? ColUrgent : ColInactive;
	unsigned long px = colors[col];

	/* in a window with alpha, a color with alpha 0 is see-through */
	if (c->argb)
		px |= 0xff000000UL;
	XSetWindowBorderWidth(dpy, c->win, border(c));
	XSetWindowBorder(dpy, c->win, px);
}

void
grabbuttons(Client *c, int focused)
{
	unsigned int i, j, locks[] = { 0, LockMask, numlock, numlock | LockMask };
	Binding *b;

	XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
	/* a click on a window that is not focused comes to us first */
	if (!focused)
		XGrabButton(dpy, AnyButton, AnyModifier, c->win, False,
		            ButtonPressMask | ButtonReleaseMask, GrabModeSync,
		            GrabModeSync, None, None);
	for (i = 0; i < (unsigned int)conf.nbinds; i++) {
		b = &conf.binds[i];
		if (!b->mouse || !b->mods)
			continue;
		for (j = 0; j < 4; j++)
			XGrabButton(dpy, b->code, b->mods | locks[j], c->win, False,
			            ButtonPressMask | ButtonReleaseMask,
			            GrabModeAsync, GrabModeAsync, None, None);
	}
}

void
focus(Client *c)
{
	static unsigned long n;
	Client *old = sel;
	XWMHints *h;

	sel = c;
	if (old && old != c) {
		setborder(old);
		grabbuttons(old, 0);
	}
	if (c) {
		c->lastfocus = ++n;
		setborder(c);
		grabbuttons(c, 1);
		/* some windows say they never want the keyboard */
		h = XGetWMHints(dpy, c->win);
		if (!h || !(h->flags & InputHint) || h->input)
			XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
		if (h)
			XFree(h);
		sendprotocol(c, atom[WMTakeFocus]);
		seturgent(c, 0);	/* it got what it wanted */
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
	}
	ewmhactive();
}

/* the shown window that had the keyboard last. If none did yet, the newest */
static Client *
lastused(void)
{
	Client *c, *best = NULL;

	for (c = clients; c; c = c->next)
		if (visible(c) && (!best || c->lastfocus >= best->lastfocus))
			best = c;
	return best;
}

/*
 * give the keyboard to a window on this desktop, so it is not left
 * with no one when you close or hide a window
 */
void
refocus(void)
{
	Window dw, under;
	unsigned int du;
	int di;
	Client *c = NULL;

	/* with "focus mouse", the window under the mouse */
	if (conf.sloppy && XQueryPointer(dpy, root, &dw, &under, &di, &di,
	                                 &di, &di, &du))
		c = wintoclient(under);
	focus(c && visible(c) ? c : lastused());
}

/* is a shown window in front of fullscreen window w[i] on its monitor? */
static int
covered(Window *w, unsigned int i, unsigned int n)
{
	Client *f = wintoclient(w[i]), *t;
	Rect a = clientmon(f), b;

	while (++i < n) {
		t = wintoclient(w[i]);
		if (!t || !visible(t) || t->trans == f->win)
			continue;	/* its own dialogs do not count */
		b = clientmon(t);
		if (a.x == b.x && a.y == b.y)
			return 1;
	}
	return 0;
}

/* which layer window w[i] goes in, -1 to leave it alone */
static int
layer(Window *w, unsigned int i, unsigned int n)
{
	Client *c = wintoclient(w[i]);
	int d;

	if (!c) {
		for (d = 0; d < ndocks; d++)
			if (docks[d] == w[i])
				return 2;
		return -1;	/* not ours */
	}
	if (!visible(c))
		return -1;	/* on another desktop: showdesk() does it */
	if (c->fullscreen && !covered(w, i, n))
		return 3;
	/* a window got in front of the game you play: not for long */
	if (c == sel && c->fullscreen && ingame())
		return 4;
	return c->above ? 1 : 0;
}

/*
 * put the shown windows in layers. From the top:
 * 4 a game that holds the mouse, if a window got in front of it,
 * 3 fullscreen windows with nothing in front of them,
 * 2 bars, 1 windows that stay on top, 0 the rest.
 * Inside a layer the order stays the same.
 */
void
restack(void)
{
	Window dw, *w, *top;
	unsigned int i, j, n, k = 0;
	int *lay, l;
	Client *c;

	if (!XQueryTree(dpy, root, &dw, &dw, &w, &n) || !w)
		return;
	top = malloc(n * sizeof(*top));
	lay = malloc(n * sizeof(*lay));
	if (top && lay) {
		for (i = 0; i < n; i++)
			lay[i] = layer(w, i, n);
		/* a dialog stays in front of its window */
		for (i = 0; i < n; i++)
			if ((c = wintoclient(w[i])) && c->trans && lay[i] >= 0)
				for (j = 0; j < n; j++)
					if (w[j] == c->trans)
						lay[i] = MAX(lay[i], lay[j]);
		for (l = 4; l >= 0; l--)
			for (i = n; i > 0; i--)
				if (lay[i - 1] == l)
					top[k++] = w[i - 1];
		XRestackWindows(dpy, top, k);
	}
	free(top);
	free(lay);
	XFree(w);
	ewmhstacking();
}

/* bring a window and its dialogs to the front of its layer */
void
raiseclient(Client *c)
{
	Client *t;

	if (c == sel || !ingame()) {	/* not in front of your game */
		XRaiseWindow(dpy, c->win);
		for (t = clients; t; t = t->next)
			if (t->trans == c->win && visible(t))
				XRaiseWindow(dpy, t->win);
	}
	restack();
}

void
lowerclient(Client *c)
{
	XLowerWindow(dpy, c->win);
	restack();
}

static int
hasposition(Window w, XWindowAttributes *wa)
{
	XSizeHints h;
	long supplied;

	if (!XGetWMNormalHints(dpy, w, &h, &supplied))
		return 0;
	return (h.flags & USPosition) ||
	       ((h.flags & PPosition) && (wa->x || wa->y));
}

void
manage(Window w, int adopt)
{
	XWindowAttributes wa;
	XWMHints *h;
	Window tw = None;
	Client *c, *t = NULL, **p;
	Rect r, m = { 0 };
	long v, type[8];
	int nt, behind, b = conf.borderwidth;

	if (!XGetWindowAttributes(dpy, w, &wa) || wa.override_redirect ||
	    wintoclient(w))
		return;
	/* bars, desktop icons and popups are not ours to manage */
	nt = getcards(w, atom[NetWMType], type, 8);
	if (inlist(type, nt, atom[NetTypeDock])) {
		adddock(w);
		restack();	/* before it shows: behind fullscreen windows */
		XMapWindow(dpy, w);
		return;
	}
	if (inlist(type, nt, atom[NetTypeNotification])) {
		XMapRaised(dpy, w);
		return;
	}
	if (inlist(type, nt, atom[NetTypeDesktop])) {
		XMapWindow(dpy, w);
		XLowerWindow(dpy, w);
		return;
	}

	if (!(c = calloc(1, sizeof(*c))))
		return;
	c->win = w;
	c->desk = curdesk;
	c->argb = wa.depth == 32;
	if (XGetTransientForHint(dpy, w, &tw)) {
		c->trans = tw;
		if ((t = wintoclient(tw)))
			c->desk = t->desk;
	}
	if (adopt) {
		if (getcard(w, atom[NetWMDesk], &v))
			c->desk = v;	/* 0xffffffff comes as -1, STICKY */
		if (c->desk >= conf.desktops)
			c->desk = conf.desktops - 1;
		else if (c->desk < 0 && c->desk != STICKY)
			c->desk = 0;
		c->hidden = getcard(w, atom[WMState], &v) && v == IconicState;
	} else if ((h = XGetWMHints(dpy, w))) {	/* it may ask to start hidden */
		c->hidden = (h->flags & StateHint) && h->initial_state == IconicState;
		XFree(h);
	}
	for (p = &clients; *p; p = &(*p)->next)
		;
	*p = c;
	XSelectInput(dpy, w, PropertyChangeMask | EnterWindowMask);

	/* where does it go? */
	r.x = wa.x;
	r.y = wa.y;
	r.w = wa.width + 2 * b;
	r.h = wa.height + 2 * b;
	/* the box from New is for the terminal it started. Not for a
	 * dialog, and not for a window much later: maybe it did not start */
	if (pendingtime && time(NULL) - pendingtime > 30)
		pendingtime = 0;
	if (pendingtime && !c->trans) {
		r = pending;
		pendingtime = 0;
	} else if (!adopt && !hasposition(w, &wa)) {
		if (t)
			geom(t, &m);
		else	/* a box of size 0 under the pointer */
			getptr(&m.x, &m.y);
		r.x = m.x + m.w / 2 - r.w / 2;
		r.y = m.y + m.h / 2 - r.h / 2;
		m = workarea(monat(m.x + m.w / 2, m.y + m.h / 2));
		r.x = MAX(m.x, MIN(r.x, m.x + m.w - r.w));
		r.y = MAX(m.y, MIN(r.y, m.y + m.h - r.h));
	}
	place(c, r);
	setborder(c);
	grabbuttons(c, 0);
	ewmhframe(w, b);
	ewmhinitstate(c);
	/* games often open at monitor size without asking for fullscreen.
	 * Without a border, a maximized window can have that size too */
	m = clientmon(c);
	if (!c->fullscreen && !c->maxv && !c->maxh &&
	    wa.width == m.w && wa.height == m.h)
		setfullscreen(c, 1);
	ewmhdesk(c);
	ewmhclientlist();
	ewmhstacking();

	if (!visible(c)) {
		setstate(c, c->hidden ? IconicState : NormalState);
		if (wa.map_state == IsViewable) {
			c->ignore++;
			XUnmapWindow(dpy, w);
		}
		ewmhstate(c);
		return;
	}
	setstate(c, NormalState);
	/* do not steal the keyboard from a game. Its own dialogs may come.
	 * The window goes behind the game before it shows: no blink */
	behind = !adopt && t != sel && ingame();
	if (behind)
		restack();
	XMapWindow(dpy, w);
	if (behind) {
		seturgent(c, 1);
	} else if (!adopt) {
		activate(c);
	}
}

/*
 * is a fullscreen game on, that holds the mouse? Games lock the mouse
 * with a grab. We try to grab it too: if we can not, someone has it.
 * A fullscreen terminal or video holds nothing, so it is no game.
 */
int
ingame(void)
{
	if (!sel || !sel->fullscreen)
		return 0;
	if (XGrabPointer(dpy, root, False, 0, GrabModeAsync, GrabModeAsync,
	                 None, None, CurrentTime) != GrabSuccess)
		return 1;
	XUngrabPointer(dpy, CurrentTime);
	return 0;
}

void
unmanage(Client *c)
{
	Client **p;
	int wassel = c == sel;

	for (p = &clients; *p != c; p = &(*p)->next)
		;
	*p = c->next;
	setstate(c, WithdrawnState);
	/* it may come back as a popup or inside another window. A click we
	 * still grab, but never answer, would freeze the mouse and keyboard */
	XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
	if (wassel)
		sel = NULL;
	free(c);
	restack();
	ewmhclientlist();
	if (wassel)
		refocus();
}

void
sendconfig(Client *c)
{
	XEvent ev = { 0 };
	int b = border(c);
	Rect r;

	geom(c, &r);
	ev.xconfigure = (XConfigureEvent){
		.type = ConfigureNotify, .event = c->win, .window = c->win,
		.x = r.x, .y = r.y, .width = r.w - 2 * b,
		.height = r.h - 2 * b, .border_width = b,
	};
	XSendEvent(dpy, c->win, False, StructureNotifyMask, &ev);
}

void
closeclient(Client *c)
{
	if (!sendprotocol(c, atom[WMDelete]))
		XKillClient(dpy, c->win);
}

void
hide(Client *c)
{
	if (c->hidden)
		return;
	if (visible(c)) {
		c->ignore++;
		XUnmapWindow(dpy, c->win);
	}
	c->hidden = 1;
	setstate(c, IconicState);
	ewmhstate(c);
	restack();
	if (sel == c)
		refocus();
}

/* go to a window: show it, give it the keyboard, bring it up.
 * A hidden one comes back on this desktop */
void
activate(Client *c)
{
	if (c->hidden) {
		c->hidden = 0;
		if (c->desk != STICKY)
			c->desk = curdesk;
		XMapWindow(dpy, c->win);
		setstate(c, NormalState);
		ewmhdesk(c);
		ewmhstate(c);
	} else if (!visible(c)) {
		showdesk(c->desk);
	}
	focus(c);
	raiseclient(c);
}

/* size a maximized window to fit its monitor */
static void
applymax(Client *c)
{
	Rect r = c->oldmax, m = workarea(clientmon(c));

	if (c->maxv) {
		r.y = m.y;
		r.h = m.h;
	}
	if (c->maxh) {
		r.x = m.x;
		r.w = m.w;
	}
	place(c, r);
}

void
setfullscreen(Client *c, int on)
{
	Rect r = c->oldfs;

	if (on == c->fullscreen)
		return;
	if (on) {
		geom(c, &c->oldfs);
		r = clientmon(c);
	}
	c->fullscreen = on;
	setborder(c);
	/* back from fullscreen, a maximized window fits the space it has
	 * now: the resolution or the gap may have changed */
	if (!on && (c->maxv || c->maxh))
		applymax(c);
	else
		place(c, r);
	raiseclient(c);
	ewmhframe(c->win, border(c));
	ewmhstate(c);
}

void
setabove(Client *c, int on)
{
	if (on == c->above)
		return;
	c->above = on;
	raiseclient(c);
	ewmhstate(c);
}

/* how: 1 vertical, 2 horizontal, 3 both */
void
maximize(Client *c, int how)
{
	if (c->fullscreen)
		return;
	if (!c->maxv && !c->maxh)
		geom(c, &c->oldmax);
	if (how == 3)
		c->maxv = c->maxh = !(c->maxv && c->maxh);
	else if (how == 1)
		c->maxv = !c->maxv;
	else
		c->maxh = !c->maxh;
	applymax(c);
	ewmhstate(c);
}

/* the free space changed: fit fullscreen and maximized windows again */
void
refit(void)
{
	Client *c;

	for (c = clients; c; c = c->next) {
		if (c->fullscreen)
			place(c, clientmon(c));
		else if (c->maxv || c->maxh)
			applymax(c);
	}
	ewmhdesks();
}

void
center(Client *c)
{
	Rect r, m = workarea(clientmon(c));

	geom(c, &r);
	r.x = m.x + (m.w - r.w) / 2;
	r.y = m.y + (m.h - r.h) / 2;
	moveto(c, r);
}

void
nudge(Client *c, int dx, int dy, int dw, int dh)
{
	Rect r;

	geom(c, &r);
	r.x += dx;
	r.y += dy;
	/* a window that is smaller than MINSIZE keeps its size */
	r.w = MAX(MIN(MINSIZE, r.w), r.w + dw);
	r.h = MAX(MIN(MINSIZE, r.h), r.h + dh);
	moveto(c, r);
}

/* focus the next (dir 1) or previous (dir -1) window on this desktop */
void
cycle(int dir)
{
	Client *c, *first = NULL, *last = NULL, *prev = NULL, *next = NULL;
	int seen = 0;

	for (c = clients; c; c = c->next) {
		if (c == sel) {
			seen = 1;
			continue;
		}
		if (!visible(c))
			continue;
		if (!first)
			first = c;
		if (!seen)
			prev = c;
		else if (!next)
			next = c;
		last = c;
	}
	c = dir > 0 ? (next ? next : first) : (prev ? prev : last);
	if (c)
		activate(c);
}

void
showdesk(int n)
{
	XEvent ev;
	Client *c;
	int old = curdesk;

	if (n < 0 || n >= conf.desktops)
		return;
	if (n != old)
		lastdesk = old;	/* for desktop-last */
	curdesk = n;
	restack();	/* before they show, so nothing blinks */
	for (c = clients; c; c = c->next) {
		if (!shownon(c, old) && shownon(c, n)) {
			XMapWindow(dpy, c->win);
		} else if (shownon(c, old) && !shownon(c, n)) {
			c->ignore++;
			XUnmapWindow(dpy, c->win);
		}
	}
	setcard(root, atom[NetCurDesk], curdesk);
	if (old == n && sel)
		return;
	/* the window you used last on this desktop, with "focus mouse" too.
	 * Not the one that just showed up under the mouse */
	focus(lastused());
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev))
		;
}

void
todesk(Client *c, int n)
{
	int was = visible(c);

	if (n != STICKY && (n < 0 || n >= conf.desktops))
		return;
	c->desk = n;
	restack();
	if (was && !visible(c)) {
		c->ignore++;
		XUnmapWindow(dpy, c->win);
		if (sel == c)
			refocus();
	} else if (!was && visible(c)) {
		XMapWindow(dpy, c->win);
	}
	ewmhdesk(c);
	ewmhstate(c);
}

/* turn the "look at me" color on or off. The focused window needs none */
void
seturgent(Client *c, int on)
{
	on = on && c != sel;
	if (on == c->urgent)
		return;
	c->urgent = on;
	setborder(c);
	ewmhstate(c);
}

void
updateurgent(Client *c)
{
	XWMHints *h = XGetWMHints(dpy, c->win);

	if (!h)
		return;
	if (h->flags & XUrgencyHint)	/* focus clears it */
		seturgent(c, 1);
	XFree(h);
}
