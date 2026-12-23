/* lola - a rio-like window manager for X11. see LICENSE. */
#include <signal.h>
#include <time.h>
#include <X11/Xlib.h>

#define MIN(a, b)  ((a) < (b) ? (a) : (b))
#define MAX(a, b)  ((a) > (b) ? (a) : (b))
#define LEN(a)     (sizeof(a) / sizeof((a)[0]))
#define MOUSEMASK  (ButtonPressMask | ButtonReleaseMask | PointerMotionMask)
#define STICKY     -1	/* desktop of a window that is on every desktop */
#define MAXDESKS   32
#define MAXMONS    16
#define MAXDOCKS   16
#define MAXBINDS   256
#define MAXCMDS    64
#define MAXITEMS   64	/* menu entries */
#define NAMELEN    128
#define NSTATES    7	/* window states, NetFullscreen to NetAbove */
#define MINSIZE    30	/* smallest window you can sweep or resize */

typedef struct {
	int x, y, w, h;
} Rect;

typedef struct Client Client;
struct Client {
	Window win;
	Window trans;	/* the window this one is a dialog for */
	int desk;
	int hidden, fullscreen, maxv, maxh, urgent, above;
	int argb;	/* the window has an alpha channel */
	int ignore;	/* unmaps we did ourselves */
	unsigned long lastfocus;	/* bigger: had the keyboard more lately */
	Rect oldfs;	/* size before fullscreen */
	Rect oldmax;	/* size before maximize */
	Client *next;
};

typedef struct {
	int i;
	char *s;
} Arg;

typedef void (*Func)(Client *, const Arg *);

typedef struct {
	int mouse;
	unsigned int mods, code;	/* code is a keysym or a button */
	Func fn;
	Arg arg;
} Binding;

typedef struct {
	char *name, *cmd;
} Command;

enum {
	ColActive, ColInactive, ColUrgent, ColBackground, ColMenuBg,
	ColMenuFg, ColMenuSelBg, ColMenuSelFg, ColMenuBorder, NCOLORS
};

enum { CurNormal, CurSweep, CurTarget, CurMove, CurResize, NCURSORS };

typedef struct {
	char *font, *terminal, *colors[NCOLORS], *desknames[MAXDESKS];
	int borderwidth, menuborder, moveamount, desktops, sloppy;
	int menurelease;	/* pick menu items by letting go */
	int dragrate;	/* mouse move and resize updates a second */
	int gap[4];	/* top bottom left right */
	int menupad[2];	/* left and right, top and bottom */
	Binding binds[MAXBINDS];
	int nbinds;
	Command cmds[MAXCMDS];
	int ncmds;
} Conf;

enum {
	WMProtocols, WMDelete, WMState, WMTakeFocus, WMChangeState, Utf8,
	/* everything from here on goes in _NET_SUPPORTED */
	NetSupported, NetCheck, NetWMName, NetClientList,
	NetClientListStacking, NetActive, NetClose, NetMoveResize,
	NetMoveResizeWindow, NetWMState,
	/* the window states. ewmhstate() needs them in this order */
	NetFullscreen, NetMaxV, NetMaxH, NetHidden, NetAttention, NetSticky,
	NetAbove,
	NetWMType, NetTypeDock, NetTypeDesktop, NetTypeNotification,
	NetWorkarea, NetNumDesks,
	NetCurDesk, NetDeskNames, NetDeskViewport, NetDeskGeometry, NetWMDesk,
	NetFrameExtents, NetReqFrameExtents,
	NATOMS
};

/* lola.c */
extern Display *dpy;
extern Window root;
extern int scr;
extern Conf conf;
extern unsigned long colors[NCOLORS];
extern Cursor cursors[NCURSORS];
extern Rect mons[MAXMONS];
extern int nmons;
extern Rect pending;
extern time_t pendingtime;
extern int ptrx, ptry;
extern int restarting;
extern volatile sig_atomic_t running, reloading;
void die(const char *s);
void spawn(const char *cmd);
Rect monat(int x, int y);
unsigned int getptr(int *x, int *y);

/* client.c */
extern Client *clients, *sel;
extern int curdesk, lastdesk;
Client *wintoclient(Window w);
int visible(Client *c);
void manage(Window w, int adopt);
void unmanage(Client *c);
void focus(Client *c);
void refocus(void);
void setborder(Client *c);
void grabbuttons(Client *c, int focused);
void geom(Client *c, Rect *r);
int border(Client *c);
void fitsize(Client *c, Rect *r);
void moveto(Client *c, Rect r);
Rect workarea(Rect m);
void refit(void);
void deldock(Window w);
void sendconfig(Client *c);
void closeclient(Client *c);
void hide(Client *c);
void activate(Client *c);
void restack(void);
void raiseclient(Client *c);
void lowerclient(Client *c);
void setfullscreen(Client *c, int on);
void setabove(Client *c, int on);
void maximize(Client *c, int how);
void center(Client *c);
void nudge(Client *c, int dx, int dy, int dw, int dh);
void cycle(int dir);
void showdesk(int n);
void todesk(Client *c, int n);
void updateurgent(Client *c);
void seturgent(Client *c, int on);
int ingame(void);

/* menu.c */
void menusetup(void);
void menureload(void);
int menu(const char **items, int n);
void riomenu(void);
void winmenu(void);
void appmenu(void);
void execmenu(void);
void drag(Client *c, int dir, int warp);

/* conf.c */
extern unsigned int numlock;
void loadconf(const char *path);
void grabkeys(void);
void updatenumlock(void);
unsigned int cleanmask(unsigned int state);
Binding *findbinding(int mouse, unsigned int state, unsigned int code);

/* ewmh.c */
extern Atom atom[NATOMS];
void ewmhinit(void);
void ewmhclientlist(void);
void ewmhstacking(void);
void ewmhactive(void);
void ewmhdesks(void);
void setprop(Window w, Atom prop, Atom type, void *v, int n);
void setcard(Window w, Atom prop, long v);
void ewmhdesk(Client *c);
void ewmhstate(Client *c);
void ewmhinitstate(Client *c);
void ewmhframe(Window w, int border);
const char *deskname(int i);
int inlist(long *a, int n, Atom want);
int getcards(Window w, Atom prop, long *v, int max);
int getcard(Window w, Atom prop, long *v);
void getname(Window w, char *buf, size_t size);
int sendprotocol(Client *c, Atom proto);
void clientmessage(XEvent *e);
