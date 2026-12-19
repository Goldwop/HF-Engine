// cdda3d: a stand-in for ncurses, used on every platform.
//
// Cataclysm draws all of its menus through curses, and ImTui draws through
// curses too. This header declares the part of the curses API that the game
// (ncurses_def.cpp, cata_imgui.cpp, crash.cpp) and ImTui use. The functions are
// implemented in ../curses_grid.cpp on top of an in-memory character grid,
// which the bridge sends to the client instead of to a terminal. No menu code
// has to change.
//
// Like real curses, keys and attributes are macros with the same values as
// ncurses. The game's input.h declares constants with the same names and must
// be included first, exactly as with ncurses.
#pragma once
#ifndef CATA_SRC_CDDA3D_CURSES_CURSES_H
#define CATA_SRC_CDDA3D_CURSES_CURSES_H

#include <cstddef>

// Callers set these ncurses options before including curses. This stand-in
// defines no function-like macros and always handles wide characters, so they
// change nothing; reading them here keeps -Wunused-macros quiet.
#if defined(NCURSES_NOMACROS) || defined(NCURSES_WIDECHAR)
#endif

struct WINDOW;
using chtype = int;
using mmask_t = unsigned long;

struct MEVENT {
    short id;
    int x;
    int y;
    int z;
    mmask_t bstate;
};

#define OK 0
#define ERR (-1)

#define COLOR_BLACK 0
#define COLOR_RED 1
#define COLOR_GREEN 2
#define COLOR_YELLOW 3
#define COLOR_BLUE 4
#define COLOR_MAGENTA 5
#define COLOR_CYAN 6
#define COLOR_WHITE 7
extern int COLORS;

// The color pair starts at bit 17 because nc_color::to_color_pair_index()
// (ncurses_def.cpp) reads it from there.
#define CDDA3D_COLOR_PAIR_SHIFT 17
#define CDDA3D_COLOR_PAIR_MASK 0x1ff
#define COLOR_PAIR(pair) ((pair) << CDDA3D_COLOR_PAIR_SHIFT)
#define A_BOLD (1 << 28)
#define A_BLINK (1 << 29)
// Line-drawing characters are encoded as this flag plus a VT100 letter.
#define A_ALTCHARSET 0x400000

// Same values as ncurses, which are also the values input.h expects.
#define KEY_DOWN 0402
#define KEY_UP 0403
#define KEY_LEFT 0404
#define KEY_RIGHT 0405
#define KEY_HOME 0406
#define KEY_BACKSPACE 0407
#define KEY_F0 0410
#define KEY_F(n) (KEY_F0 + (n))
#define KEY_DC 0512
#define KEY_IC 0513
#define KEY_SF 0520
#define KEY_SR 0521
#define KEY_NPAGE 0522
#define KEY_PPAGE 0523
#define KEY_ENTER 0527
#define KEY_PRINT 0532
#define KEY_A1 0534
#define KEY_A3 0535
#define KEY_B2 0536
#define KEY_C1 0537
#define KEY_C3 0540
#define KEY_BTAB 0541
#define KEY_END 0550
#define KEY_SDC 0577
#define KEY_SEND 0602
#define KEY_SHOME 0607
#define KEY_SIC 0610
#define KEY_SLEFT 0611
#define KEY_SPRINT 0616
#define KEY_SRIGHT 0622
#define KEY_MOUSE 0631
#define KEY_RESIZE 0632

// The mouse bits ImTui decodes (imtui-impl-ncurses.cpp). The client sends no
// mouse events yet; these exist only so that code compiles unchanged.
#define BUTTON1_RELEASED (1UL << 0)
#define BUTTON1_PRESSED (1UL << 1)
#define BUTTON1_CLICKED (1UL << 2)
#define BUTTON3_RELEASED (1UL << 12)
#define BUTTON3_PRESSED (1UL << 13)
#define BUTTON3_CLICKED (1UL << 14)
#define ALL_MOUSE_EVENTS ((1UL << 27) - 1)
#define REPORT_MOUSE_POSITION (1UL << 27)

extern WINDOW *stdscr;
extern WINDOW *newscr;

// Set-up and terminal modes. An in-memory screen has no terminal, so most of
// these only succeed.
WINDOW *initscr();
int endwin();
int start_color();
int init_pair( short pair, short foreground, short background );
int noecho();
int cbreak();
int keypad( WINDOW *win, bool enabled );
int set_escdelay( int milliseconds );
int curs_set( int visibility );
int mouseinterval( int milliseconds );
mmask_t mousemask( mmask_t mask, mmask_t *old_mask );
int getmouse( MEVENT *event );
bool is_term_resized( int lines, int columns );

// Windows.
WINDOW *newwin( int lines, int columns, int begin_y, int begin_x );
int delwin( WINDOW *win );
int getmaxx( const WINDOW *win );
int getmaxy( const WINDOW *win );
int getbegx( const WINDOW *win );
int getbegy( const WINDOW *win );
int getcurx( const WINDOW *win );
int getcury( const WINDOW *win );
#define getmaxyx(win, y, x) ((y) = getmaxy(win), (x) = getmaxx(win))

// Drawing.
int wattron( WINDOW *win, int attributes );
int wattroff( WINDOW *win, int attributes );
int wmove( WINDOW *win, int y, int x );
int waddch( WINDOW *win, chtype ch );
int mvwaddch( WINDOW *win, int y, int x, chtype ch );
int waddwstr( WINDOW *win, const wchar_t *text );
int wprintw( WINDOW *win, const char *format, ... );
int mvwprintw( WINDOW *win, int y, int x, const char *format, ... );
int mvwhline( WINDOW *win, int y, int x, chtype ch, int length );
int mvwvline( WINDOW *win, int y, int x, chtype ch, int length );
int wborder( WINDOW *win, chtype left, chtype right, chtype top, chtype bottom,
             chtype top_left, chtype top_right, chtype bottom_left, chtype bottom_right );
int werase( WINDOW *win );
int wclear( WINDOW *win );
int erase();
int clear();

// Presenting: wnoutrefresh() copies a window onto the screen and doupdate()
// hands the screen to the bridge.
int wredrawln( WINDOW *win, int first_line, int line_count );
int wnoutrefresh( WINDOW *win );
int wrefresh( WINDOW *win );
int refresh();
int doupdate();

// Input comes from the client (see ../client_input.h).
void timeout( int milliseconds );
int getch();
int wgetch( WINDOW *win );
int ungetch( int key );

#endif // CATA_SRC_CDDA3D_CURSES_CURSES_H
