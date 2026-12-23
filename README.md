# lola

A small window manager for X11 that looks and feels like rio from Plan 9.

![lola with three terminals, a hidden window and the rio menu open](screenshot.png)

lola has no title bars and no buttons. Windows get a thin border, and
you do the rest with a right-click menu or the keyboard. You set it up
with one small text file, like cwm, and it reads the file again
without a restart. It also speaks EWMH, so games, Steam, bars and
tools like `wmctrl` work.

- About 3000 lines of C, with short comments. The program is about
  56 kB.
- Needs only Xlib, Xft and Xrandr.
- Plain POSIX: builds with `make` or `bmake`, on glibc or musl.
- 0BSD license.


## Features

- **The rio menu:** New, Resize, Move, Delete and Hide. Esc stops any
  of them.
- **More menus:** all windows that are not hidden, your own apps,
  and a run menu that knows every program in your `$PATH` (like
  `menu-exec` in cwm).
- **Desktops:** up to 32, with names, and a key to jump back to the
  last one.
- **Focus by click** (like rio) **or by mouse.** When you go back to
  a desktop, the keyboard goes to the window you used last there.
  When you close or hide a window, it goes to the window under the
  mouse (with focus by mouse) or to the one you used last.
- **Window states:** fullscreen, maximize, "always on top" and
  "sticky" (on every desktop).
- **More than one monitor**, through Xrandr.
- **Games and Steam:** fullscreen games cover the bar, other windows
  do not steal the keyboard from a game that holds the mouse or cover
  it, and Steam's own title bar can move and resize its window.
- **Bars** (like polybar or lemonbar) stay in front of windows, but
  behind fullscreen ones.


## Install

You need a C compiler, `make`, and the Xlib, Xft and Xrandr headers.

| System        | Packages                                       |
|---------------|------------------------------------------------|
| Debian/Ubuntu | `libx11-dev libxft-dev libxrandr-dev`          |
| Arch          | `libx11 libxft libxrandr`                      |
| Fedora        | `libX11-devel libXft-devel libXrandr-devel`    |
| Void          | `libX11-devel libXft-devel libXrandr-devel`    |
| Alpine        | `libx11-dev libxft-dev libxrandr-dev`          |

Then:

```sh
make
sudo make install
```

This puts `lola` in `/usr/local/bin`. Change that with `PREFIX`, and
use `DESTDIR` for packages. You can set `CFLAGS` and `LDFLAGS` too:
lola keeps the flags it needs. `make uninstall` takes it out again.

The default build is small and has no debug symbols. To debug lola:

```sh
make clean
make CFLAGS=-g LDFLAGS=
```

If `make` can not find freetype, tell it where it is:

```sh
# OpenBSD
make FREETYPEINC=/usr/X11R6/include/freetype2

# FreeBSD
make X11INC=/usr/local/include X11LIB=/usr/local/lib \
     FREETYPEINC=/usr/local/include/freetype2
```


## Run

Put this at the end of `~/.xinitrc`, then run `startx`:

```sh
exec lola
```

To pick lola in a login screen, save this as
`/usr/share/xsessions/lola.desktop`:

```ini
[Desktop Entry]
Name=lola
Exec=lola
Type=XSession
```

Options:

```
lola [-v] [-c file]

  -c file   read this config file, not ~/.lolarc
  -v        print the version
```


## Use it

### The mouse

Right-click on the desktop for the rio menu, then click an item:

| Item   | What it does                               |
|--------|--------------------------------------------|
| New    | Drag a box. A terminal opens in it.        |
| Resize | Click a window, then drag its new box.     |
| Move   | Hold the button on a window and drag it.   |
| Delete | Click a window to close it.                |
| Hide   | Click a window to hide it.                 |

Hidden windows show up at the bottom of the menu. Pick one to bring it
back. A window that asks to start hidden (like `xterm -iconic`) starts
there. Esc, or a click outside, closes a menu.

| Mouse                    | What it does                       |
|--------------------------|------------------------------------|
| Left click on desktop    | menu of windows (not hidden ones)  |
| Middle click on desktop  | menu of your apps                  |
| Right click on desktop   | the rio menu                       |
| Super + left drag        | move a window                      |
| Super + right drag       | resize a window                    |
| Super + middle click     | the rio menu, over a window too    |

Other clicks on a window, like Ctrl-click, go to the window.

### The keyboard

The default keys use Super (the Windows key):

| Keys                  | What they do                    |
|-----------------------|---------------------------------|
| Super+Return          | open a terminal                 |
| Super+d               | run a program (type its name)   |
| Super+q               | close the window                |
| Super+h               | hide it                         |
| Super+f               | fullscreen                      |
| Super+m               | maximize                        |
| Super+c               | center                          |
| Super+Tab             | next window                     |
| Super+Shift+Tab       | previous window                 |
| Super+arrows          | move the window                 |
| Super+Shift+arrows    | resize the window               |
| Super+1 ... 4         | go to a desktop                 |
| Super+Shift+1 ... 4   | send the window to a desktop    |
| Super+Shift+r         | read the config again           |
| Super+Ctrl+Shift+r    | restart lola                    |
| Super+Shift+q         | quit                            |

### The run menu

Super+d opens a menu of every program in your `$PATH`. Type the start
of a name and only the programs that match stay.

- Up and Down, the mouse or its wheel pick one. Return or a click
  runs it.
- Tab fills in what all the matches start with.
- If nothing matches, Return runs what you typed, so you can add
  arguments: `mlterm -e htop`.
- Ctrl-u clears the line, Ctrl-a shows all programs, Esc closes it.


## Config

lola works without a config file. To change things, copy
`example_lolarc` to `~/.lolarc` and edit it. The comments in it
explain each option.

```sh
cp example_lolarc ~/.lolarc
```

After a change, press Super+Shift+r or run `pkill -HUP lola`. If a
line is wrong, lola says so on stderr and keeps going.

| Option         | Default            | What it does                                        |
|----------------|--------------------|-----------------------------------------------------|
| `font`         | `monospace:size=10`| menu font, in fontconfig format                     |
| `borderwidth`  | `4`                | window border, in pixels                            |
| `menuborder`   | `2`                | menu border, in pixels                              |
| `menupadding`  | `16 2`             | space around menu text: sides, then top and bottom  |
| `moveamount`   | `20`               | pixels the arrow keys move or resize a window       |
| `desktops`     | `4`                | how many desktops (1 to 32)                         |
| `desktopnames` | none               | names for bars and pagers: `web code chat games`    |
| `focus`        | `click`            | `click` or `mouse`                                  |
| `menuselect`   | `click`            | `click` an item, or hold, move and `release`        |
| `dragrate`     | `60`               | updates a second when you drag; 144 for 144 Hz      |
| `gap`          | `0 0 0 0`          | space kept free at the edges: top bottom left right |
| `terminal`     | `xterm`            | what New and Super+Return start                     |
| `color`        | rio colors         | `active inactive urgent background menubg menufg menuselbg menuselfg menuborder` |
| `command`      | none               | an entry in the app menu: `command Steam steam`     |

Use `color background none` to keep your own wallpaper.

### Keys and buttons

```
bind-key   4-Return terminal
bind-key   4S-p     "scrot ~/shot.png"
bind-mouse 4-1      window-move
unbind-key 4-q
unbind-key all
```

Modifiers come before the dash: `4` is Super, `S` Shift, `C` Control
and `M` Alt. Keys are X keysyms like `Return`, `Tab`, `a` or `F1`. Any
keysym on a key works, like `percent` or `KP_2`, and so do keys from a
second keyboard layout.
Buttons are numbers: 1 left, 2 middle, 3 right. Without a modifier, a
button works on the desktop only.

These are the functions you can bind. Anything else is run as a shell
command.

```
menu window-menu app-menu exec-menu terminal close hide lower above
sticky fullscreen maximize vmaximize hmaximize center cycle rcycle
window-move window-resize move-left move-right move-up move-down
resize-left resize-right resize-up resize-down desktop-1 ... desktop-32
window-to-desktop-1 ... window-to-desktop-32 desktop-next desktop-prev
desktop-last reload restart quit
```


## Games and Steam

- A window that asks for fullscreen gets the whole monitor, with no
  border. So does a window that opens at the size of a monitor.
- New windows do not take the keyboard from a fullscreen game that
  holds the mouse (most games lock it while you play). They open
  behind the game, and their border turns the "urgent" color until
  you go to them. Press Super+Tab to do that. Other fullscreen
  windows, like a terminal or a video, are no game: a new window opens
  in front of them.
- The game's own dialogs still show in front of it. Other programs
  can not pull you out of the game, and no window gets in front of
  it: not one that puts itself on top, and not a hidden one that comes
  back. You can still leave the game, with Super+Tab or tools like
  `wmctrl -a` and `xdotool windowactivate`.
- Notifications still show over a game. While one shows, the game can
  be a little slower (it is no longer the only thing on the screen).
- When a game changes the screen resolution, lola notices.
- With more than one monitor, fullscreen and maximize use the monitor
  the window is on.
- A fullscreen window covers the bar. If you bring another window in
  front of it, the bar shows again until you go back to the game.


## Bars

lola does not ask a bar how much space it needs. Keep the space free
yourself with `gap`. For a 28 pixel bar at the top:

```
gap 28 0 0 0
```

Maximized and new windows stay out of the gap. Fullscreen windows
cover it. Bars get no border and no focus.

polybar works as it is. Leave its `override-redirect` off (that is
the default): lola does not see such a bar, so windows can go over it.


## Scripting

lola has no control tool of its own. It speaks EWMH, so the usual
tools work:

```sh
wmctrl -l                                   # list windows
wmctrl -a firefox                           # go to a window
wmctrl -s 1                                 # go to desktop 2
wmctrl -r :ACTIVE: -b toggle,fullscreen
wmctrl -r :ACTIVE: -b toggle,above
wmctrl -r :ACTIVE: -e 0,10,10,800,600       # move and resize
xdotool key super+Return                    # press a key
```

And signals:

```sh
pkill -HUP lola     # read the config again
pkill lola          # quit
```


## Tips

- **Java programs show a gray window?** Add this to your `~/.xinitrc`
  or shell profile:
  ```sh
  export _JAVA_AWT_WM_NONREPARENTING=1
  ```
- **Boxes instead of letters in menus?** lola uses only the font you
  pick. Pick one that has those letters (Japanese, for example).
- **See-through terminals:** with a compositor like picom, windows with
  a see-through background still get a solid border.
- **Super + drag and browser tabs stop working, but keys still work?**
  X thinks a mouse button is still down, often a side button. Press
  and let go of every button on the mouse once. To see which one it
  is (this needs `xinput`):
  ```sh
  for i in $(xinput list --id-only | tr -dc '0-9\n'); do
      xinput query-state $i 2>/dev/null | grep -q 'button.*=down' &&
          xinput list --name-only $i && xinput query-state $i | grep =down
  done
  ```


## Hacking

| File       | What is in it                                      |
|------------|----------------------------------------------------|
| `lola.h`   | types, and the list of all functions               |
| `lola.c`   | start up, the event loop, and the events           |
| `client.c` | windows: open, close, focus, move, hide, desktops  |
| `menu.c`   | menus, and moving windows with the mouse           |
| `conf.c`   | the config file, keys and mouse buttons            |
| `ewmh.c`   | how programs and games talk to the window manager  |

Start with `main()` in `lola.c`. It calls `setup()`, then `run()`,
which waits for X events and hands each one to `handle()`. `handle()`
calls one small function per event, like `buttonpress()` or
`maprequest()`.

To add a function you can bind, write it in `conf.c` and put its name
in the `funcs[]` table there.

To try a change without leaving your session, run it in a window with
Xephyr:

```sh
Xephyr :1 -screen 1280x800 &
DISPLAY=:1 ./lola -c example_lolarc
```


## License

0BSD. Do what you want with it. See [LICENSE.md](LICENSE.md).
