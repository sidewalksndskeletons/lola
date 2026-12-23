/* lola - a rio-like window manager for X11. see LICENSE. */
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xrandr.h>
#include <errno.h>
#include <locale.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "lola.h"

Display *dpy;
Window root;
int scr;
Conf conf;
unsigned long colors[NCOLORS];
Cursor cursors[NCURSORS];
Rect mons[MAXMONS];
int nmons;
Rect pending;		/* the box from New in the rio menu */
time_t pendingtime;	/* when New was picked. 0: no box */
int ptrx, ptry;		/* where the pointer was when a binding ran */
int restarting;
volatile sig_atomic_t running = 1, reloading;

static char *conffile;
static int hasrandr, rrbase;
static int colorok[NCOLORS];

void
die(const char *s)
{
	fprintf(stderr, "lola: %s\n", s);
	exit(1);
}

void
spawn(const char *cmd)
{
	if (!cmd || !*cmd || fork() != 0)
		return;
	/* the program must be able to wait for its own children */
	signal(SIGCHLD, SIG_DFL);
	setsid();
	close(ConnectionNumber(dpy));
	execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
	_exit(127);
}

Rect
monat(int x, int y)
{
	int i;

	for (i = 0; i < nmons; i++)
		if (x >= mons[i].x && x < mons[i].x + mons[i].w &&
		    y >= mons[i].y && y < mons[i].y + mons[i].h)
			return mons[i];
	return mons[0];
}

/* where the pointer is. returns the buttons and modifiers that are down */
unsigned int
getptr(int *x, int *y)
{
	Window dw;
	unsigned int mask;
	int di;

	XQueryPointer(dpy, root, &dw, &dw, x, y, &di, &di, &mask);
	return mask;
}

static void
updatemons(void)
{
	XRRMonitorInfo *m;
	int i, n = 0;

	nmons = 0;
	if (hasrandr && (m = XRRGetMonitors(dpy, root, True, &n))) {
		for (i = 0; i < n && nmons < MAXMONS; i++)
			mons[nmons++] = (Rect){ m[i].x, m[i].y, m[i].width,
			                        m[i].height };
		XRRFreeMonitors(m);
	}
	if (nmons == 0)
		mons[nmons++] = (Rect){ 0, 0, DisplayWidth(dpy, scr),
		                        DisplayHeight(dpy, scr) };
}

/* read the config again and apply it */
static void
reload(void)
{
	Colormap cmap = DefaultColormap(dpy, scr);
	XColor col, exact;
	Client *c;
	int i;

	loadconf(conffile);
	for (i = 0; i < NCOLORS; i++) {
		if (colorok[i])
			XFreeColors(dpy, cmap, &colors[i], 1, 0);
		colors[i] = BlackPixel(dpy, scr);
		colorok[i] = 0;
		if (i == ColBackground && !strcmp(conf.colors[i], "none"))
			continue;
		if ((colorok[i] = XAllocNamedColor(dpy, cmap, conf.colors[i],
		                                   &col, &exact)))
			colors[i] = col.pixel;
		else
			fprintf(stderr, "lola: bad color %s\n", conf.colors[i]);
	}
	if (colorok[ColBackground]) {
		XSetWindowBackground(dpy, root, colors[ColBackground]);
		XClearWindow(dpy, root);
	}
	menureload();
	updatenumlock();
	grabkeys();
	for (c = clients; c; c = c->next) {
		if (c->desk >= conf.desktops)
			todesk(c, conf.desktops - 1);
		setborder(c);
		grabbuttons(c, c == sel);
		ewmhframe(c->win, border(c));
	}
	if (curdesk >= conf.desktops)
		showdesk(conf.desktops - 1);
	refit();
}

static void
buttonpress(XEvent *e)
{
	XButtonEvent *ev = &e->xbutton;
	Client *c = wintoclient(ev->window);
	Binding *b = findbinding(1, ev->state, ev->button);

	ptrx = ev->x_root;
	ptry = ev->y_root;
	if (!c) {
		/* a window that does not use buttons passes them on to the
		 * root window, but it is not the desktop */
		if (b && ev->window == root && !wintoclient(ev->subwindow))
			b->fn(NULL, &b->arg);
		return;
	}
	activate(c);
	/* on windows, only bindings with a modifier count. Other
	 * clicks, like ctrl-click, go on to the window */
	if (!cleanmask(ev->state))
		b = NULL;
	XAllowEvents(dpy, b ? AsyncPointer : ReplayPointer, CurrentTime);
	if (b)
		b->fn(c, &b->arg);
}

static void
keypress(XEvent *e)
{
	XKeyEvent *ev = &e->xkey;
	Binding *b = findbinding(0, ev->state, ev->keycode);

	ptrx = ev->x_root;
	ptry = ev->y_root;
	if (b)
		b->fn(sel, &b->arg);
}

static void
configurerequest(XEvent *e)
{
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	XWindowChanges wc = { ev->x, ev->y, ev->width, ev->height,
	                      ev->border_width, ev->above, ev->detail };
	Client *c = wintoclient(ev->window);

	if (c && c->fullscreen) {
		sendconfig(c);
		return;
	}
	/* no window may get in front of a game that holds the mouse */
	if (c != sel && (ev->value_mask & CWStackMode) && ingame())
		ev->value_mask &= ~(CWSibling | CWStackMode);
	/* a maximized window keeps the sides that are maximized */
	if (c && c->maxv)
		ev->value_mask &= ~(CWY | CWHeight);
	if (c && c->maxh)
		ev->value_mask &= ~(CWX | CWWidth);
	if (c)
		ev->value_mask &= ~CWBorderWidth;
	XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
	/* a bar or window that puts itself on top still keeps its layer */
	if (ev->value_mask & CWStackMode)
		restack();
	if (c)
		sendconfig(c);
}

static void
maprequest(XEvent *e)
{
	Client *c = wintoclient(e->xmaprequest.window);

	if (!c) {
		manage(e->xmaprequest.window, 0);
	} else if (c->hidden && !ingame()) {
		activate(c);
	} else if (!visible(c)) {
		/* on another desktop, or hidden while you play */
		seturgent(c, 1);
	}
}

static void
unmapnotify(XEvent *e)
{
	Client *c = wintoclient(e->xunmap.window);

	if (!c)
		deldock(e->xunmap.window);
	else if (c->ignore > 0 && !e->xunmap.send_event)
		c->ignore--;
	else
		unmanage(c);
}

static void
destroynotify(XEvent *e)
{
	Client *c = wintoclient(e->xdestroywindow.window);

	if (c)
		unmanage(c);
	else
		deldock(e->xdestroywindow.window);
}

static void
enternotify(XEvent *e)
{
	XCrossingEvent *ev = &e->xcrossing;
	Client *c = wintoclient(ev->window);

	if (conf.sloppy && c && c != sel && ev->mode == NotifyNormal &&
	    ev->detail != NotifyInferior)
		focus(c);
}

static void
propertynotify(XEvent *e)
{
	XPropertyEvent *ev = &e->xproperty;
	Client *c = wintoclient(ev->window);

	if (c && ev->atom == XA_WM_HINTS)
		updateurgent(c);
}

static void
mappingnotify(XEvent *e)
{
	unsigned int old = numlock;
	Client *c;

	XRefreshKeyboardMapping(&e->xmapping);
	if (e->xmapping.request == MappingPointer)
		return;
	updatenumlock();
	grabkeys();
	/* the buttons only care which modifier num lock is. Some mice
	 * send these often in games: do not grab them all again */
	for (c = clients; numlock != old && c; c = c->next)
		grabbuttons(c, c == sel);
}

/* a monitor was added or a game changed the resolution */
static void
screenchange(XEvent *e)
{
	XRRUpdateConfiguration(e);
	updatemons();
	refit();
}

static void
handle(XEvent *e)
{
	switch (e->type) {
	case ButtonPress:      buttonpress(e);      break;
	case KeyPress:         keypress(e);         break;
	case ConfigureRequest: configurerequest(e); break;
	case MapRequest:       maprequest(e);       break;
	case UnmapNotify:      unmapnotify(e);      break;
	case DestroyNotify:    destroynotify(e);    break;
	case EnterNotify:      enternotify(e);      break;
	case PropertyNotify:   propertynotify(e);   break;
	case ClientMessage:    clientmessage(e);    break;
	case MappingNotify:    mappingnotify(e);    break;
	default:
		if (hasrandr && e->type == rrbase + RRScreenChangeNotify)
			screenchange(e);
	}
}

static int
xerror(Display *d, XErrorEvent *e)
{
	/* windows can vanish any time; ignore it */
	return 0;
}

static int
xerrorstart(Display *d, XErrorEvent *e)
{
	die("another window manager is running");
	return 0;
}

static void
onsignal(int sig)
{
	if (sig == SIGHUP)
		reloading = 1;
	else
		running = 0;
}

static void
setup(void)
{
	struct sigaction sa = { .sa_handler = onsignal };
	XWindowAttributes wa;
	Window dw, *wins;
	unsigned int i, n;
	long v;
	int err;

	/* the locale tells X how to read old window titles */
	setlocale(LC_CTYPE, "");
	if (!(dpy = XOpenDisplay(NULL)))
		die("cannot open display");
	scr = DefaultScreen(dpy);
	root = RootWindow(dpy, scr);

	XSetErrorHandler(xerrorstart);
	/* button release too, or a quick click can lose it before
	 * a menu or a drag takes the mouse */
	XSelectInput(dpy, root, SubstructureRedirectMask |
	             SubstructureNotifyMask | ButtonPressMask |
	             ButtonReleaseMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);

	/* no SA_RESTART, so a signal wakes up poll() */
	sigemptyset(&sa.sa_mask);
	sigaction(SIGHUP, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	/* no zombies: from spawn(), or started by .xinitrc before lola */
	sa.sa_handler = SIG_IGN;
	sigaction(SIGCHLD, &sa, NULL);

	if ((hasrandr = XRRQueryExtension(dpy, &rrbase, &err)))
		XRRSelectInput(dpy, root, RRScreenChangeNotifyMask);
	updatemons();

	cursors[CurNormal] = XCreateFontCursor(dpy, XC_left_ptr);
	cursors[CurSweep] = XCreateFontCursor(dpy, XC_crosshair);
	cursors[CurTarget] = XCreateFontCursor(dpy, XC_target);
	cursors[CurMove] = XCreateFontCursor(dpy, XC_fleur);
	cursors[CurResize] = XCreateFontCursor(dpy, XC_bottom_right_corner);
	XDefineCursor(dpy, root, cursors[CurNormal]);

	menusetup();
	ewmhinit();
	/* after a restart, stay on the same desktop */
	if (!getcard(root, atom[NetCurDesk], &v))
		v = 0;
	reload();
	showdesk(v >= 0 && v < conf.desktops ? v : 0);

	/* take over windows that are already there: shown ones, and the
	 * hidden ones and those on other desktops from before a restart */
	if (XQueryTree(dpy, root, &dw, &dw, &wins, &n)) {
		for (i = 0; i < n; i++)
			if (XGetWindowAttributes(dpy, wins[i], &wa) &&
			    !wa.override_redirect &&
			    (wa.map_state == IsViewable ||
			     (getcard(wins[i], atom[WMState], &v) &&
			      v != WithdrawnState)))
				manage(wins[i], 1);
		if (wins)
			XFree(wins);
	}
	refocus();
}

static void
run(void)
{
	XEvent ev;
	struct pollfd p = { .fd = ConnectionNumber(dpy), .events = POLLIN };

	while (running) {
		if (reloading) {
			reloading = 0;
			reload();
		}
		if (XPending(dpy)) {
			XNextEvent(dpy, &ev);
			handle(&ev);
		} else if (poll(&p, 1, -1) < 0 && errno != EINTR) {
			die("poll failed");
		}
	}
}

static void
cleanup(void)
{
	Client *c;

	/* on quit, show windows from other desktops so none get lost */
	if (!restarting)
		for (c = clients; c; c = c->next)
			if (!c->hidden)
				XMapWindow(dpy, c->win);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XCloseDisplay(dpy);
}

int
main(int argc, char *argv[])
{
	char path[4096], *home = getenv("HOME");
	int i;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-v"))
			die("version " VERSION);
		else if (!strcmp(argv[i], "-c") && i + 1 < argc)
			conffile = argv[++i];
		else
			die("usage: lola [-v] [-c file]");
	}
	if (!conffile && home) {
		snprintf(path, sizeof(path), "%s/.lolarc", home);
		conffile = path;
	}
	setup();
	run();
	cleanup();
	if (restarting) {
		execvp(argv[0], argv);
		die("restart failed");
	}
	return 0;
}
