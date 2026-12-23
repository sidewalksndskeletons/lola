/* lola - the config file, key and mouse bindings */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lola.h"

unsigned int numlock;

/* the defaults are a config file too. ~/.lolarc comes after them */
static const char defaults[] =
	"font monospace:size=10\n"
	"borderwidth 4\n"
	"menuborder 2\n"
	"moveamount 20\n"
	"menupadding 16 2\n"
	"desktops 4\n"
	"focus click\n"
	"menuselect click\n"
	"dragrate 60\n"
	"gap 0 0 0 0\n"
	"terminal xterm\n"
	"color active #55aaaa\n"
	"color inactive #9eeeee\n"
	"color urgent #dd5555\n"
	"color background #777777\n"
	"color menubg #eaffea\n"
	"color menufg #000000\n"
	"color menuselbg #448844\n"
	"color menuselfg #eaffea\n"
	"color menuborder #88cc88\n"
	"bind-mouse 1 window-menu\n"
	"bind-mouse 2 app-menu\n"
	"bind-mouse 3 menu\n"
	"bind-mouse 4-1 window-move\n"
	"bind-mouse 4-2 menu\n"
	"bind-mouse 4-3 window-resize\n"
	"bind-key 4-Return terminal\n"
	"bind-key 4-d exec-menu\n"
	"bind-key 4-q close\n"
	"bind-key 4-h hide\n"
	"bind-key 4-f fullscreen\n"
	"bind-key 4-m maximize\n"
	"bind-key 4-c center\n"
	"bind-key 4-Tab cycle\n"
	"bind-key 4S-Tab rcycle\n"
	"bind-key 4-Left move-left\n"
	"bind-key 4-Right move-right\n"
	"bind-key 4-Up move-up\n"
	"bind-key 4-Down move-down\n"
	"bind-key 4S-Left resize-left\n"
	"bind-key 4S-Right resize-right\n"
	"bind-key 4S-Up resize-up\n"
	"bind-key 4S-Down resize-down\n"
	"bind-key 4-1 desktop-1\n"
	"bind-key 4-2 desktop-2\n"
	"bind-key 4-3 desktop-3\n"
	"bind-key 4-4 desktop-4\n"
	"bind-key 4S-1 window-to-desktop-1\n"
	"bind-key 4S-2 window-to-desktop-2\n"
	"bind-key 4S-3 window-to-desktop-3\n"
	"bind-key 4S-4 window-to-desktop-4\n"
	"bind-key 4S-r reload\n"
	"bind-key 4CS-r restart\n"
	"bind-key 4S-q quit\n";

/* functions you can bind */
static void f_menu(Client *c, const Arg *a) { riomenu(); }
static void f_winmenu(Client *c, const Arg *a) { winmenu(); }
static void f_appmenu(Client *c, const Arg *a) { appmenu(); }
static void f_execmenu(Client *c, const Arg *a) { execmenu(); }
static void f_terminal(Client *c, const Arg *a) { spawn(conf.terminal); }
static void f_exec(Client *c, const Arg *a) { spawn(a->s); }
static void f_close(Client *c, const Arg *a) { if (c) closeclient(c); }
static void f_hide(Client *c, const Arg *a) { if (c) hide(c); }
static void f_lower(Client *c, const Arg *a) { if (c) lowerclient(c); }
static void f_above(Client *c, const Arg *a) { if (c) setabove(c, !c->above); }
static void f_full(Client *c, const Arg *a) { if (c) setfullscreen(c, !c->fullscreen); }
static void f_max(Client *c, const Arg *a) { if (c) maximize(c, a->i); }
static void f_center(Client *c, const Arg *a) { if (c) center(c); }
static void f_cycle(Client *c, const Arg *a) { cycle(a->i); }
static void f_move(Client *c, const Arg *a) { drag(c, 8, 0); }
static void f_resize(Client *c, const Arg *a) { drag(c, 4, 1); }
static void f_desk(Client *c, const Arg *a) { showdesk(a->i); }
static void f_desklast(Client *c, const Arg *a) { showdesk(lastdesk); }
static void f_todesk(Client *c, const Arg *a) { if (c) todesk(c, a->i); }
static void f_reload(Client *c, const Arg *a) { reloading = 1; }
static void f_restart(Client *c, const Arg *a) { restarting = 1; running = 0; }
static void f_quit(Client *c, const Arg *a) { running = 0; }

static void
f_sticky(Client *c, const Arg *a)
{
	if (c)
		todesk(c, c->desk == STICKY ? curdesk : STICKY);
}

static void
f_deskrel(Client *c, const Arg *a)
{
	showdesk((curdesk + a->i + conf.desktops) % conf.desktops);
}

static void
f_nudge(Client *c, const Arg *a)
{
	static const int d[8][4] = {
		{ -1, 0, 0, 0 }, { 1, 0, 0, 0 }, { 0, -1, 0, 0 }, { 0, 1, 0, 0 },
		{ 0, 0, -1, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, -1 }, { 0, 0, 0, 1 },
	};
	int s = conf.moveamount;

	if (c)
		nudge(c, d[a->i][0] * s, d[a->i][1] * s, d[a->i][2] * s,
		      d[a->i][3] * s);
}

static const struct {
	char name[16];
	Func fn;
	int arg;
} funcs[] = {
	{ "menu",          f_menu,     0 },
	{ "window-menu",   f_winmenu,  0 },
	{ "app-menu",      f_appmenu,  0 },
	{ "exec-menu",     f_execmenu, 0 },
	{ "terminal",      f_terminal, 0 },
	{ "close",         f_close,    0 },
	{ "hide",          f_hide,     0 },
	{ "lower",         f_lower,    0 },
	{ "sticky",        f_sticky,   0 },
	{ "above",         f_above,    0 },
	{ "fullscreen",    f_full,     0 },
	{ "maximize",      f_max,      3 },
	{ "vmaximize",     f_max,      1 },
	{ "hmaximize",     f_max,      2 },
	{ "center",        f_center,   0 },
	{ "cycle",         f_cycle,    1 },
	{ "rcycle",        f_cycle,   -1 },
	{ "window-move",   f_move,     0 },
	{ "window-resize", f_resize,   0 },
	{ "move-left",     f_nudge,    0 },
	{ "move-right",    f_nudge,    1 },
	{ "move-up",       f_nudge,    2 },
	{ "move-down",     f_nudge,    3 },
	{ "resize-left",   f_nudge,    4 },
	{ "resize-right",  f_nudge,    5 },
	{ "resize-up",     f_nudge,    6 },
	{ "resize-down",   f_nudge,    7 },
	{ "desktop-next",  f_deskrel,  1 },
	{ "desktop-prev",  f_deskrel, -1 },
	{ "desktop-last",  f_desklast, 0 },
	{ "reload",        f_reload,   0 },
	{ "restart",       f_restart,  0 },
	{ "quit",          f_quit,     0 },
};

static const char *colornames[NCOLORS] = {
	"active", "inactive", "urgent", "background", "menubg",
	"menufg", "menuselbg", "menuselfg", "menuborder"
};

static const char *file;
static int line;

static void
warn(const char *msg, const char *what)
{
	fprintf(stderr, "lola: %s:%d: %s %s\n", file, line, msg, what);
}

static void
setstr(char **p, const char *s)
{
	free(*p);
	*p = strdup(s);
}

/* the next word. "quoted words" can have spaces */
static char *
word(char **s)
{
	char *p = *s + strspn(*s, " \t"), *w;

	if (*p == '"') {
		w = ++p;
		p += strcspn(p, "\"");
	} else {
		w = p;
		p += strcspn(p, " \t");
	}
	if (*p)
		*p++ = '\0';
	*s = p;
	return w;
}

/* the rest of the line, without spaces at the end or quotes around it */
static char *
rest(char **s)
{
	char *p = *s + strspn(*s, " \t"), *e = p + strlen(p);

	while (e > p && (e[-1] == ' ' || e[-1] == '\t'))
		*--e = '\0';
	if (e - p >= 2 && *p == '"' && e[-1] == '"') {
		*--e = '\0';
		p++;
	}
	*s = e;
	return p;
}

/* the next word as a number between lo and hi */
static int
num(char **s, int lo, int hi)
{
	long n = strtol(word(s), NULL, 10);

	return n < lo ? lo : n > hi ? hi : n;
}

/* "4S-Return" or "C-3": modifiers, a dash, then a key or a button */
static int
parsecombo(const char *s, int mouse, unsigned int *mods, unsigned int *code)
{
	const char *k = strchr(s, '-'), *p;

	*mods = 0;
	if (k) {
		for (p = s; p < k; p++) {
			switch (*p) {
			case 'C': *mods |= ControlMask; break;
			case 'M': *mods |= Mod1Mask;    break;
			case '4': *mods |= Mod4Mask;    break;
			case 'S': *mods |= ShiftMask;   break;
			default:  return 0;
			}
		}
		k++;
	} else {
		k = s;
	}
	if (mouse)
		*code = atoi(k);
	else
		*code = XStringToKeysym(k);
	return *code != 0;
}

static void
unbind(int mouse, const char *combo)
{
	unsigned int mods, code;
	int i, all = !strcmp(combo, "all");

	if (!all && !parsecombo(combo, mouse, &mods, &code)) {
		warn("bad key or button", combo);
		return;
	}
	for (i = 0; i < conf.nbinds; i++) {
		Binding *b = &conf.binds[i];
		if (b->mouse != mouse ||
		    (!all && (b->mods != mods || b->code != code)))
			continue;
		free(b->arg.s);
		conf.binds[i--] = conf.binds[--conf.nbinds];
	}
}

/* "desktop-3" with name "desktop-" gives 2. Anything else -1:
 * "desktop-1-script" is a command, and there is no desktop 0 */
static int
desknum(const char *s, const char *name)
{
	size_t len = strlen(name);
	char *end;
	long n;

	if (strncmp(s, name, len))
		return -1;
	n = strtol(s + len, &end, 10);
	return end == s + len || *end || n < 1 || n > MAXDESKS ? -1 : n - 1;
}

static void
bind(int mouse, const char *combo, const char *fn)
{
	Binding b;
	unsigned int i;
	int n;

	memset(&b, 0, sizeof(b));
	b.mouse = mouse;
	/* check it first: a typo should not delete the old binding */
	if (!parsecombo(combo, mouse, &b.mods, &b.code)) {
		warn("bad key or button", combo);
		return;
	}
	if (!*fn) {
		warn("nothing to do for", combo);
		return;
	}
	unbind(mouse, combo);
	if (conf.nbinds >= MAXBINDS) {
		warn("too many bindings at", combo);
		return;
	}
	for (i = 0; i < LEN(funcs) && strcmp(fn, funcs[i].name); i++)
		;
	if (i < LEN(funcs)) {
		b.fn = funcs[i].fn;
		b.arg.i = funcs[i].arg;
	} else if ((n = desknum(fn, "desktop-")) >= 0) {
		b.fn = f_desk;
		b.arg.i = n;
	} else if ((n = desknum(fn, "window-to-desktop-")) >= 0) {
		b.fn = f_todesk;
		b.arg.i = n;
	} else {
		/* not a function, so it is a command to run */
		b.fn = f_exec;
		b.arg.s = strdup(fn);
	}
	conf.binds[conf.nbinds++] = b;
}

static void
parseline(char *s)
{
	char *k, *a;
	int i;

	s[strcspn(s, "\r\n")] = '\0';
	k = word(&s);
	if (!*k || *k == '#')
		return;
	if (!strcmp(k, "font")) {
		setstr(&conf.font, rest(&s));
	} else if (!strcmp(k, "terminal")) {
		setstr(&conf.terminal, rest(&s));
	} else if (!strcmp(k, "borderwidth")) {
		conf.borderwidth = num(&s, 0, 100);
	} else if (!strcmp(k, "menuborder")) {
		conf.menuborder = num(&s, 0, 100);
	} else if (!strcmp(k, "menupadding")) {
		for (i = 0; i < 2; i++)
			conf.menupad[i] = num(&s, 0, 1000);
	} else if (!strcmp(k, "moveamount")) {
		conf.moveamount = num(&s, 1, 1000);
	} else if (!strcmp(k, "desktops")) {
		conf.desktops = num(&s, 1, MAXDESKS);
	} else if (!strcmp(k, "desktopnames")) {
		for (i = 0; i < MAXDESKS; i++) {
			free(conf.desknames[i]);
			conf.desknames[i] = NULL;
		}
		for (i = 0; i < MAXDESKS && *(a = word(&s)); i++)
			conf.desknames[i] = strdup(a);
	} else if (!strcmp(k, "focus")) {
		conf.sloppy = !strcmp(word(&s), "mouse");
	} else if (!strcmp(k, "menuselect")) {
		conf.menurelease = !strcmp(word(&s), "release");
	} else if (!strcmp(k, "dragrate")) {
		conf.dragrate = num(&s, 1, 1000);
	} else if (!strcmp(k, "gap")) {
		for (i = 0; i < 4; i++)
			conf.gap[i] = num(&s, 0, 10000);
	} else if (!strcmp(k, "color")) {
		a = word(&s);
		for (i = 0; i < NCOLORS && strcmp(a, colornames[i]); i++)
			;
		if (i == NCOLORS)
			warn("unknown color", a);
		else
			setstr(&conf.colors[i], word(&s));
	} else if (!strcmp(k, "command")) {
		if (conf.ncmds >= MAXCMDS)
			return;
		a = word(&s);
		conf.cmds[conf.ncmds].name = strdup(a);
		conf.cmds[conf.ncmds++].cmd = strdup(rest(&s));
	} else if (!strcmp(k, "bind-key") || !strcmp(k, "bind-mouse")) {
		a = word(&s);
		bind(k[5] == 'm', a, rest(&s));
	} else if (!strcmp(k, "unbind-key") || !strcmp(k, "unbind-mouse")) {
		unbind(k[7] == 'm', word(&s));
	} else {
		warn("unknown keyword", k);
	}
}

static void
freeconf(void)
{
	int i;

	free(conf.font);
	free(conf.terminal);
	for (i = 0; i < NCOLORS; i++)
		free(conf.colors[i]);
	for (i = 0; i < MAXDESKS; i++)
		free(conf.desknames[i]);
	for (i = 0; i < conf.nbinds; i++)
		free(conf.binds[i].arg.s);
	for (i = 0; i < conf.ncmds; i++) {
		free(conf.cmds[i].name);
		free(conf.cmds[i].cmd);
	}
	memset(&conf, 0, sizeof(conf));
}

static void
readconf(const char *name, FILE *f)
{
	char buf[1024];
	int ch;

	if (!f)
		return;
	file = name;
	for (line = 1; fgets(buf, sizeof(buf), f); line++) {
		/* too long: skip the rest, it is not a line of its own */
		if (!strchr(buf, '\n') && !feof(f)) {
			warn("line too long", "");
			while ((ch = fgetc(f)) != EOF && ch != '\n')
				;
			continue;
		}
		parseline(buf);
	}
	fclose(f);
}

void
loadconf(const char *path)
{
	freeconf();
	readconf("defaults", fmemopen((char *)defaults, sizeof(defaults) - 1, "r"));
	if (path)
		readconf(path, fopen(path, "r"));
}

/* which modifier is num lock? it changes from keyboard to keyboard */
void
updatenumlock(void)
{
	XModifierKeymap *m = XGetModifierMapping(dpy);
	KeyCode nl = XKeysymToKeycode(dpy, XStringToKeysym("Num_Lock"));
	int i, j;

	numlock = 0;
	for (i = 0; i < 8; i++)
		for (j = 0; j < m->max_keypermod; j++)
			if (nl && m->modifiermap[i * m->max_keypermod + j] == nl)
				numlock = 1 << i;
	XFreeModifiermap(m);
}

/* caps lock and num lock should not change what a key does */
unsigned int
cleanmask(unsigned int state)
{
	return state & ~(numlock | LockMask) & (ShiftMask | ControlMask |
	       Mod1Mask | Mod2Mask | Mod3Mask | Mod4Mask | Mod5Mask);
}

void
grabkeys(void)
{
	unsigned int j, locks[] = { 0, LockMask, numlock, numlock | LockMask };
	KeyCode kc;
	int i;

	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	for (i = 0; i < conf.nbinds; i++) {
		if (conf.binds[i].mouse ||
		    !(kc = XKeysymToKeycode(dpy, conf.binds[i].code)))
			continue;
		for (j = 0; j < 4; j++)
			XGrabKey(dpy, kc, conf.binds[i].mods | locks[j], root,
			         True, GrabModeAsync, GrabModeAsync);
	}
}

/* the binding for this keycode or button, or NULL. The keysym of a binding
 * can be any one on the key, so look for the key that grabkeys() grabbed */
Binding *
findbinding(int mouse, unsigned int state, unsigned int code)
{
	Binding *b;

	for (b = conf.binds; b < conf.binds + conf.nbinds; b++)
		if (b->mouse == mouse && b->mods == cleanmask(state) &&
		    (mouse ? b->code : XKeysymToKeycode(dpy, b->code)) == code)
			return b;
	return NULL;
}
