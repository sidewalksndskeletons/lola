/* lola - EWMH and ICCCM: how programs (and games) talk to the wm */
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>

#include "lola.h"

Atom atom[NATOMS];

static const char *atomnames[NATOMS] = {
	"WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_STATE", "WM_TAKE_FOCUS",
	"WM_CHANGE_STATE", "UTF8_STRING",
	"_NET_SUPPORTED", "_NET_SUPPORTING_WM_CHECK", "_NET_WM_NAME",
	"_NET_CLIENT_LIST", "_NET_CLIENT_LIST_STACKING", "_NET_ACTIVE_WINDOW",
	"_NET_CLOSE_WINDOW", "_NET_WM_MOVERESIZE", "_NET_MOVERESIZE_WINDOW",
	"_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN",
	"_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ",
	"_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_DEMANDS_ATTENTION",
	"_NET_WM_STATE_STICKY", "_NET_WM_STATE_ABOVE",
	"_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK",
	"_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_NOTIFICATION",
	"_NET_WORKAREA",
	"_NET_NUMBER_OF_DESKTOPS", "_NET_CURRENT_DESKTOP",
	"_NET_DESKTOP_NAMES", "_NET_DESKTOP_VIEWPORT",
	"_NET_DESKTOP_GEOMETRY", "_NET_WM_DESKTOP",
	"_NET_FRAME_EXTENTS", "_NET_REQUEST_FRAME_EXTENTS",
};

static void
setcards(Window w, Atom prop, long *v, int n)
{
	XChangeProperty(dpy, w, prop, XA_CARDINAL, 32, PropModeReplace,
	                (unsigned char *)v, n);
}

void
setcard(Window w, Atom prop, long v)
{
	setcards(w, prop, &v, 1);
}

void
ewmhinit(void)
{
	Window w;

	XInternAtoms(dpy, (char **)atomnames, NATOMS, False, atom);
	/* a tiny window that says "a wm called lola is running" */
	w = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XChangeProperty(dpy, w, atom[NetCheck], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)&w, 1);
	XChangeProperty(dpy, root, atom[NetCheck], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)&w, 1);
	XChangeProperty(dpy, w, atom[NetWMName], atom[Utf8], 8,
	                PropModeReplace, (unsigned char *)"lola", 4);
	XChangeProperty(dpy, root, atom[NetSupported], XA_ATOM, 32,
	                PropModeReplace, (unsigned char *)&atom[NetSupported],
	                NATOMS - NetSupported);
	ewmhclientlist();
}

/* our windows, from bottom to top */
void
ewmhstacking(void)
{
	static Window last[1024];
	static int nlast = -1;
	Window w[1024], dw, *kids;
	unsigned int i, nk;
	int n = 0;

	if (XQueryTree(dpy, root, &dw, &dw, &kids, &nk)) {
		for (i = 0; i < nk && n < 1024; i++)
			if (wintoclient(kids[i]))
				w[n++] = kids[i];
		if (kids)
			XFree(kids);
	}
	/* most raises change nothing: do not wake up bars for nothing */
	if (n == nlast && !memcmp(w, last, n * sizeof(*w)))
		return;
	memcpy(last, w, n * sizeof(*w));
	nlast = n;
	XChangeProperty(dpy, root, atom[NetClientListStacking], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)w, n);
}

/* our windows, oldest first. Only when one comes or goes: bars read
 * the whole list again each time it is written */
void
ewmhclientlist(void)
{
	Window w[1024];
	Client *c;
	int n = 0;

	for (c = clients; c && n < 1024; c = c->next)
		w[n++] = c->win;
	XChangeProperty(dpy, root, atom[NetClientList], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)w, n);
}

void
ewmhactive(void)
{
	static Window last = ~0UL;	/* no window has this number */
	Window w = sel ? sel->win : None;

	if (w == last)
		return;
	last = w;
	XChangeProperty(dpy, root, atom[NetActive], XA_WINDOW, 32,
	                PropModeReplace, (unsigned char *)&w, 1);
}

const char *
deskname(int i)
{
	static char num[16];

	if (i >= 0 && i < MAXDESKS && conf.desknames[i])
		return conf.desknames[i];
	snprintf(num, sizeof(num), "%d", i + 1);
	return num;
}

/* everything about desktops a bar or pager wants to know */
void
ewmhdesks(void)
{
	char names[MAXDESKS * NAMELEN];
	long area[MAXDESKS * 4], view[MAXDESKS * 2] = { 0 }, size[2];
	Rect r;
	const char *s;
	int i, len = 0;

	r.x = r.y = 0;
	r.w = size[0] = DisplayWidth(dpy, scr);
	r.h = size[1] = DisplayHeight(dpy, scr);
	r = workarea(r);
	for (i = 0; i < conf.desktops; i++) {
		s = deskname(i);
		if (len + strlen(s) + 1 < sizeof(names)) {
			memcpy(names + len, s, strlen(s) + 1);
			len += strlen(s) + 1;
		}
		area[4 * i] = r.x;
		area[4 * i + 1] = r.y;
		area[4 * i + 2] = r.w;
		area[4 * i + 3] = r.h;
	}
	setcard(root, atom[NetNumDesks], conf.desktops);
	setcards(root, atom[NetDeskGeometry], size, 2);
	setcards(root, atom[NetDeskViewport], view, 2 * conf.desktops);
	setcards(root, atom[NetWorkarea], area, 4 * conf.desktops);
	XChangeProperty(dpy, root, atom[NetDeskNames], atom[Utf8], 8,
	                PropModeReplace, (unsigned char *)names, len);
}

void
ewmhdesk(Client *c)
{
	setcard(c->win, atom[NetWMDesk], c->desk);	/* STICKY: 0xffffffff */
}

/* the states lola keeps track of */
static int
ours(Atom a)
{
	return a == atom[NetFullscreen] || a == atom[NetMaxV] ||
	       a == atom[NetMaxH] || a == atom[NetHidden] ||
	       a == atom[NetAttention] || a == atom[NetSticky] ||
	       a == atom[NetAbove];
}

void
ewmhstate(Client *c)
{
	long old[32];
	Atom a[40];
	int i, n, k = 0;

	/* keep the states we do not know, like "skip taskbar" */
	n = getcards(c->win, atom[NetWMState], old, 32);
	for (i = 0; i < n; i++)
		if (!ours(old[i]))
			a[k++] = old[i];
	if (c->fullscreen)
		a[k++] = atom[NetFullscreen];
	if (c->maxv)
		a[k++] = atom[NetMaxV];
	if (c->maxh)
		a[k++] = atom[NetMaxH];
	if (c->hidden)
		a[k++] = atom[NetHidden];
	if (c->urgent)
		a[k++] = atom[NetAttention];
	if (c->desk == STICKY)
		a[k++] = atom[NetSticky];
	if (c->above)
		a[k++] = atom[NetAbove];
	/* nothing changed: do not wake the program up for nothing */
	if (k == n && !memcmp(a, old, n * sizeof(*a)))
		return;
	XChangeProperty(dpy, c->win, atom[NetWMState], XA_ATOM, 32,
	                PropModeReplace, (unsigned char *)a, k);
}

/* states a new window asks for before it is shown */
void
ewmhinitstate(Client *c)
{
	long a[32];
	int n = getcards(c->win, atom[NetWMState], a, 32);

	/* read them all first: maximize() and the rest rewrite the list */
	if (inlist(a, n, atom[NetSticky]))
		c->desk = STICKY;
	c->above = inlist(a, n, atom[NetAbove]);
	if (inlist(a, n, atom[NetMaxV]))
		maximize(c, 1);
	if (inlist(a, n, atom[NetMaxH]))
		maximize(c, 2);
	if (inlist(a, n, atom[NetFullscreen]))
		setfullscreen(c, 1);
	ewmhstate(c);
}

void
ewmhframe(Window w, int b)
{
	long ext[4] = { b, b, b, b };

	setcards(w, atom[NetFrameExtents], ext, 4);
}

/* is want one of the n atoms in a? (atoms are numbers too) */
int
inlist(long *a, int n, Atom want)
{
	while (n-- > 0)
		if ((Atom)a[n] == want)
			return 1;
	return 0;
}

/* up to max numbers from a property. returns how many there were */
int
getcards(Window w, Atom prop, long *v, int max)
{
	unsigned long i, n, after;
	unsigned char *data = NULL;
	Atom type;
	int fmt;

	if (XGetWindowProperty(dpy, w, prop, 0, max, False, AnyPropertyType,
	                       &type, &fmt, &n, &after, &data) != Success)
		return 0;
	if (!data || fmt != 32)
		n = 0;
	for (i = 0; i < n; i++)
		v[i] = ((long *)data)[i];
	if (data)
		XFree(data);
	return n;
}

int
getcard(Window w, Atom prop, long *v)
{
	return getcards(w, prop, v, 1) == 1;
}

/* a title property. An empty one counts as none */
static int
gettitle(Window w, Atom a, XTextProperty *tp)
{
	if (!XGetTextProperty(dpy, w, tp, a))
		return 0;
	if (tp->nitems)
		return 1;
	XFree(tp->value);
	return 0;
}

void
getname(Window w, char *buf, size_t size)
{
	XTextProperty tp;
	char **list = NULL;
	size_t n;
	int count, len;

	if (!gettitle(w, atom[NetWMName], &tp) &&
	    !gettitle(w, XA_WM_NAME, &tp)) {
		snprintf(buf, size, "?");
		return;
	}
	/* titles in an old encoding are turned into UTF-8. Not STRING:
	 * it should be Latin-1, but most programs put UTF-8 in it */
	if (tp.encoding != XA_STRING && tp.encoding != atom[Utf8] &&
	    Xutf8TextPropertyToTextList(dpy, &tp, &list, &count) >= Success &&
	    count > 0 && list) {
		len = snprintf(buf, size, "%s", list[0]);
		XFreeStringList(list);
	} else {
		len = snprintf(buf, size, "%s", (char *)tp.value);
	}
	XFree(tp.value);
	/* if it was cut, do not leave half a letter at the end */
	if (len >= (int)size) {
		n = strlen(buf);
		while (n > 0 && ((unsigned char)buf[n - 1] & 0xc0) == 0x80)
			n--;
		if (n > 0 && ((unsigned char)buf[n - 1] & 0x80))
			n--;
		buf[n] = '\0';
	}
}

int
sendprotocol(Client *c, Atom proto)
{
	XEvent ev;
	Atom *p;
	int n, found = 0;

	if (XGetWMProtocols(dpy, c->win, &p, &n)) {
		found = inlist((long *)p, n, proto);
		XFree(p);
	}
	if (!found)
		return 0;
	memset(&ev, 0, sizeof(ev));
	ev.type = ClientMessage;
	ev.xclient.window = c->win;
	ev.xclient.message_type = atom[WMProtocols];
	ev.xclient.format = 32;
	ev.xclient.data.l[0] = proto;
	ev.xclient.data.l[1] = CurrentTime;
	XSendEvent(dpy, c->win, False, NoEventMask, &ev);
	return 1;
}

/* action: 0 remove, 1 add, 2 toggle */
static int
want(int now, long action)
{
	return action == 2 ? !now : action == 1;
}

/* a program asks to turn one of its _NET_WM_STATEs on or off */
static void
netstate(Client *c, Atom a, long action)
{
	int sticky = c->desk == STICKY;

	if (a == atom[NetFullscreen]) {
		setfullscreen(c, want(c->fullscreen, action));
	} else if (a == atom[NetMaxV]) {
		if (want(c->maxv, action) != c->maxv)
			maximize(c, 1);
	} else if (a == atom[NetMaxH]) {
		if (want(c->maxh, action) != c->maxh)
			maximize(c, 2);
	} else if (a == atom[NetSticky]) {
		if (want(sticky, action) != sticky)
			todesk(c, sticky ? curdesk : STICKY);
	} else if (a == atom[NetAbove]) {
		setabove(c, want(c->above, action));
	} else if (a == atom[NetAttention]) {
		seturgent(c, want(c->urgent, action));
	}
}

/*
 * a program with its own title bar (like steam) wants to be moved
 * or resized: l[0], l[1] pointer, l[2] what to do.
 */
static void
moveresize(Client *c, long *l)
{
	Window dw;
	unsigned int mask;
	int di;

	XQueryPointer(dpy, root, &dw, &dw, &di, &di, &di, &di, &mask);
	if (l[2] <= 8 && !(mask & (Button1Mask | Button2Mask | Button3Mask)))
		return;	/* the button is already up */
	ptrx = l[0];
	ptry = l[1];
	if (l[2] == 10)
		drag(c, 8, 0);	/* move with the keyboard: same thing here */
	else if (l[2] == 9)
		drag(c, 4, 1);	/* resize with the keyboard */
	else if (l[2] >= 0 && l[2] <= 8)
		drag(c, l[2], 0);
}

void
clientmessage(XEvent *e)
{
	XClientMessageEvent *ev = &e->xclient;
	Client *c = wintoclient(ev->window);
	Atom t = ev->message_type;
	long *l = ev->data.l;
	Rect r;

	if (t == atom[NetCurDesk]) {
		showdesk(l[0]);
	} else if (t == atom[NetReqFrameExtents]) {
		ewmhframe(ev->window, conf.borderwidth);
	} else if (!c) {
		return;
	} else if (t == atom[NetActive]) {
		/* in a game, a program (1) may not pull you out. Tools may */
		if (c != sel && l[0] == 1 && ingame()) {
			seturgent(c, 1);
			return;
		}
		activate(c);
	} else if (t == atom[NetClose]) {
		closeclient(c);
	} else if (t == atom[NetMoveResize]) {
		moveresize(c, l);
	} else if (t == atom[NetMoveResizeWindow]) {
		/* like wmctrl -e: bits 8 to 11 say which of x y w h are set */
		geom(c, &r);
		if (l[0] & 1 << 8)
			r.x = l[1];
		if (l[0] & 1 << 9)
			r.y = l[2];
		if (l[0] & 1 << 10)
			r.w = l[3] + 2 * conf.borderwidth;
		if (l[0] & 1 << 11)
			r.h = l[4] + 2 * conf.borderwidth;
		moveto(c, r);
	} else if (t == atom[NetWMDesk]) {
		todesk(c, l[0]);	/* 0xffffffff comes as -1, STICKY */
	} else if (t == atom[NetWMState]) {
		netstate(c, l[1], l[0]);	/* no atom is 0 */
		netstate(c, l[2], l[0]);
	} else if (t == atom[WMChangeState] && l[0] == IconicState) {
		hide(c);
	}
}
