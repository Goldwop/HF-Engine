// cdda3d: in-memory implementation of the curses subset declared in curses/curses.h.
//
// As in real curses, each window owns its cells, wnoutrefresh() copies the cells
// that changed onto a shared screen, and doupdate() presents that screen. Here
// "presenting" means sending it to the 3D client.
#include "curses/curses.h"

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "client_input.h"
#include "link.h"
#include "screen.h"

namespace
{

// The fixed size of the engine screen the client shows for menus.
constexpr int screen_lines = 40;
constexpr int screen_columns = 130;

struct Cell {
    char32_t ch = U' ';
    uint16_t foreground = COLOR_WHITE;
    uint16_t background = COLOR_BLACK;

    bool operator==( const Cell &other ) const {
        return ch == other.ch && foreground == other.foreground && background == other.background;
    }
    bool operator!=( const Cell &other ) const {
        return !( *this == other );
    }
};

std::map<int, std::pair<short, short>> color_pairs;
std::vector<int> ungot_keys;
int input_timeout_ms = -1;

Cell styled_cell( const char32_t ch, const int attributes )
{
    Cell cell;
    cell.ch = ch;
    const auto pair = color_pairs.find( ( attributes >> CDDA3D_COLOR_PAIR_SHIFT ) & CDDA3D_COLOR_PAIR_MASK );
    if( pair != color_pairs.end() ) {
        cell.foreground = pair->second.first;
        cell.background = pair->second.second;
    }
    const bool is_bold = ( attributes & A_BOLD ) != 0;
    if( is_bold && cell.foreground < 8 ) {
        cell.foreground += 8;
    }
    return cell;
}

// ncurses encodes line-drawing characters as a flag plus a VT100 letter.
char32_t to_unicode( const chtype ch )
{
    if( ( ch & A_ALTCHARSET ) == 0 ) {
        return static_cast<char32_t>( ch );
    }
    switch( ch & 0xff ) {
        case 'j':
            return U'┘';
        case 'k':
            return U'┐';
        case 'l':
            return U'┌';
        case 'm':
            return U'└';
        case 'n':
            return U'┼';
        case 'q':
            return U'─';
        case 't':
            return U'├';
        case 'u':
            return U'┤';
        case 'v':
            return U'┴';
        case 'w':
            return U'┬';
        case 'x':
            return U'│';
        default:
            return U'?';
    }
}

std::u32string decode_utf8( const std::string &text )
{
    std::u32string result;
    size_t i = 0;
    while( i < text.size() ) {
        const unsigned char lead = text[i];
        const int length = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        char32_t code = length == 1 ? lead : lead & ( 0x7f >> length );
        for( int k = 1; k < length && i + k < text.size(); ++k ) {
            code = ( code << 6 ) | ( text[i + k] & 0x3f );
        }
        result.push_back( code );
        i += length;
    }
    return result;
}

void append_utf8( std::string &out, const char32_t code )
{
    if( code < 0x80 ) {
        out.push_back( static_cast<char>( code ) );
    } else if( code < 0x800 ) {
        out.push_back( static_cast<char>( 0xc0 | ( code >> 6 ) ) );
        out.push_back( static_cast<char>( 0x80 | ( code & 0x3f ) ) );
    } else if( code < 0x10000 ) {
        out.push_back( static_cast<char>( 0xe0 | ( code >> 12 ) ) );
        out.push_back( static_cast<char>( 0x80 | ( ( code >> 6 ) & 0x3f ) ) );
        out.push_back( static_cast<char>( 0x80 | ( code & 0x3f ) ) );
    } else {
        out.push_back( static_cast<char>( 0xf0 | ( code >> 18 ) ) );
        out.push_back( static_cast<char>( 0x80 | ( ( code >> 12 ) & 0x3f ) ) );
        out.push_back( static_cast<char>( 0x80 | ( ( code >> 6 ) & 0x3f ) ) );
        out.push_back( static_cast<char>( 0x80 | ( code & 0x3f ) ) );
    }
}

void append_json_character( std::string &out, const char32_t code )
{
    if( code == U'"' || code == U'\\' ) {
        out.push_back( '\\' );
        out.push_back( static_cast<char>( code ) );
    } else if( code < 0x20 ) {
        out.push_back( ' ' );
    } else {
        append_utf8( out, code );
    }
}

} // namespace

struct WINDOW {
    int lines;
    int columns;
    int begin_y;
    int begin_x;
    int cursor_y = 0;
    int cursor_x = 0;
    int attributes = 0;
    std::vector<Cell> cells;
    std::vector<bool> changed;

    WINDOW( const int lines, const int columns, const int begin_y, const int begin_x ) :
        lines( lines ), columns( columns ), begin_y( begin_y ), begin_x( begin_x ),
        cells( static_cast<size_t>( lines ) * columns ),
        changed( cells.size(), true ) {}

    bool contains( const int y, const int x ) const {
        return y >= 0 && y < lines && x >= 0 && x < columns;
    }

    void set( const int y, const int x, const Cell &cell ) {
        if( !contains( y, x ) ) {
            return;
        }
        const size_t index = static_cast<size_t>( y ) * columns + x;
        if( cells[index] != cell ) {
            cells[index] = cell;
            changed[index] = true;
        }
    }

    void put( const char32_t ch ) {
        if( ch == U'\n' ) {
            cursor_x = 0;
            ++cursor_y;
            return;
        }
        set( cursor_y, cursor_x, styled_cell( ch, attributes ) );
        if( ++cursor_x >= columns ) {
            cursor_x = 0;
            ++cursor_y;
        }
    }
};

namespace
{

WINDOW &screen()
{
    static WINDOW instance( screen_lines, screen_columns, 0, 0 );
    return instance;
}

bool screen_needs_presenting = true;
bool screen_streaming = false;

// Encodes the screen as rows of runs: [foreground, background, "text"].
std::string encode_screen()
{
    const WINDOW &source = screen();
    std::string json = R"({"type":"screen","rows":[)";
    for( int y = 0; y < source.lines; ++y ) {
        json += y == 0 ? "[" : ",[";
        for( int x = 0; x < source.columns; ) {
            const Cell &first = source.cells[static_cast<size_t>( y ) * source.columns + x];
            json += x == 0 ? "[" : ",[";
            json += std::to_string( first.foreground ) + ',' + std::to_string( first.background ) + ",\"";
            for( ; x < source.columns; ++x ) {
                const Cell &cell = source.cells[static_cast<size_t>( y ) * source.columns + x];
                if( cell.foreground != first.foreground || cell.background != first.background ) {
                    break;
                }
                append_json_character( json, cell.ch );
            }
            json += "\"]";
        }
        json += ']';
    }
    json += "]}";
    return json;
}

int print_formatted( WINDOW *win, const char *format, va_list arguments )
{
    va_list measuring;
    va_copy( measuring, arguments );
    const int length = std::vsnprintf( nullptr, 0, format, measuring );
    va_end( measuring );
    if( length < 0 ) {
        return ERR;
    }
    std::string text( length + 1, '\0' );
    std::vsnprintf( &text[0], text.size(), format, arguments );
    text.resize( length );
    for( const char32_t ch : decode_utf8( text ) ) {
        win->put( ch );
    }
    return OK;
}

} // namespace

int COLORS = 256;
WINDOW *stdscr = nullptr;
WINDOW *newscr = nullptr;

WINDOW *initscr()
{
    stdscr = new WINDOW( screen_lines, screen_columns, 0, 0 );
    newscr = &screen();
    return stdscr;
}

int endwin()
{
    return OK;
}

int start_color()
{
    return OK;
}

int init_pair( const short pair, const short foreground, const short background )
{
    color_pairs[pair] = { foreground, background };
    return OK;
}

// Terminal modes have no meaning for an in-memory screen.
int noecho()
{
    return OK;
}
int cbreak()
{
    return OK;
}
int keypad( WINDOW *, bool )
{
    return OK;
}
int set_escdelay( int )
{
    return OK;
}
int curs_set( int )
{
    return OK;
}
int mouseinterval( int )
{
    return OK;
}
mmask_t mousemask( mmask_t, mmask_t * )
{
    return 0;
}
int getmouse( MEVENT * )
{
    return ERR;
}
bool is_term_resized( int, int )
{
    return false;
}

WINDOW *newwin( const int lines, const int columns, const int begin_y, const int begin_x )
{
    // As in curses, a size of zero means "to the edge of the screen".
    return new WINDOW( lines > 0 ? lines : std::max( 1, screen_lines - begin_y ),
                       columns > 0 ? columns : std::max( 1, screen_columns - begin_x ),
                       begin_y, begin_x );
}

int delwin( WINDOW *win )
{
    delete win;
    return OK;
}

int getmaxx( const WINDOW *win )
{
    return win->columns;
}
int getmaxy( const WINDOW *win )
{
    return win->lines;
}
int getbegx( const WINDOW *win )
{
    return win->begin_x;
}
int getbegy( const WINDOW *win )
{
    return win->begin_y;
}
int getcurx( const WINDOW *win )
{
    return win->cursor_x;
}
int getcury( const WINDOW *win )
{
    return win->cursor_y;
}

int wattron( WINDOW *win, const int attributes )
{
    if( ( attributes >> CDDA3D_COLOR_PAIR_SHIFT ) & CDDA3D_COLOR_PAIR_MASK ) {
        win->attributes &= ~( CDDA3D_COLOR_PAIR_MASK << CDDA3D_COLOR_PAIR_SHIFT );
    }
    win->attributes |= attributes;
    return OK;
}

int wattroff( WINDOW *win, const int attributes )
{
    constexpr int color_field = CDDA3D_COLOR_PAIR_MASK << CDDA3D_COLOR_PAIR_SHIFT;
    // As in ncurses, turning off any colour turns off the colour field.
    const int cleared = ( attributes & color_field ) != 0 ? attributes | color_field : attributes;
    win->attributes &= ~cleared;
    return OK;
}

int wmove( WINDOW *win, const int y, const int x )
{
    if( !win->contains( y, x ) ) {
        return ERR;
    }
    win->cursor_y = y;
    win->cursor_x = x;
    return OK;
}

int waddch( WINDOW *win, const chtype ch )
{
    win->put( to_unicode( ch ) );
    return OK;
}

int mvwaddch( WINDOW *win, const int y, const int x, const chtype ch )
{
    return wmove( win, y, x ) == OK ? waddch( win, ch ) : ERR;
}

int waddwstr( WINDOW *win, const wchar_t *text )
{
    for( ; *text != L'\0'; ++text ) {
        win->put( static_cast<char32_t>( *text ) );
    }
    return OK;
}

int wprintw( WINDOW *win, const char *format, ... )
{
    va_list arguments;
    va_start( arguments, format );
    const int result = print_formatted( win, format, arguments );
    va_end( arguments );
    return result;
}

int mvwprintw( WINDOW *win, const int y, const int x, const char *format, ... )
{
    if( wmove( win, y, x ) != OK ) {
        return ERR;
    }
    va_list arguments;
    va_start( arguments, format );
    const int result = print_formatted( win, format, arguments );
    va_end( arguments );
    return result;
}

int mvwhline( WINDOW *win, const int y, const int x, const chtype ch, const int length )
{
    for( int i = 0; i < length; ++i ) {
        win->set( y, x + i, styled_cell( to_unicode( ch ), win->attributes ) );
    }
    return OK;
}

int mvwvline( WINDOW *win, const int y, const int x, const chtype ch, const int length )
{
    for( int i = 0; i < length; ++i ) {
        win->set( y + i, x, styled_cell( to_unicode( ch ), win->attributes ) );
    }
    return OK;
}

int wborder( WINDOW *win, const chtype left, const chtype right, const chtype top,
             const chtype bottom, const chtype top_left, const chtype top_right,
             const chtype bottom_left, const chtype bottom_right )
{
    const int last_y = win->lines - 1;
    const int last_x = win->columns - 1;
    mvwvline( win, 1, 0, left, last_y - 1 );
    mvwvline( win, 1, last_x, right, last_y - 1 );
    mvwhline( win, 0, 1, top, last_x - 1 );
    mvwhline( win, last_y, 1, bottom, last_x - 1 );
    mvwhline( win, 0, 0, top_left, 1 );
    mvwhline( win, 0, last_x, top_right, 1 );
    mvwhline( win, last_y, 0, bottom_left, 1 );
    mvwhline( win, last_y, last_x, bottom_right, 1 );
    return OK;
}

int werase( WINDOW *win )
{
    for( int y = 0; y < win->lines; ++y ) {
        for( int x = 0; x < win->columns; ++x ) {
            win->set( y, x, Cell{} );
        }
    }
    win->cursor_y = 0;
    win->cursor_x = 0;
    return OK;
}

int wclear( WINDOW *win )
{
    werase( win );
    std::fill( win->changed.begin(), win->changed.end(), true );
    return OK;
}

int erase()
{
    return werase( stdscr );
}

int clear()
{
    return wclear( stdscr );
}

int wredrawln( WINDOW *win, const int first_line, const int line_count )
{
    const int end_line = std::min( win->lines, first_line + line_count );
    for( int y = std::max( 0, first_line ); y < end_line; ++y ) {
        const auto row = win->changed.begin() + static_cast<size_t>( y ) * win->columns;
        std::fill( row, row + win->columns, true );
    }
    return OK;
}

int wnoutrefresh( WINDOW *win )
{
    for( int y = 0; y < win->lines; ++y ) {
        for( int x = 0; x < win->columns; ++x ) {
            const size_t index = static_cast<size_t>( y ) * win->columns + x;
            if( win->changed[index] ) {
                screen().set( win->begin_y + y, win->begin_x + x, win->cells[index] );
                win->changed[index] = false;
                screen_needs_presenting = true;
            }
        }
    }
    return OK;
}

int doupdate()
{
    if( screen_streaming && screen_needs_presenting ) {
        cdda3d::send_line( encode_screen() );
        screen_needs_presenting = false;
    }
    return OK;
}

namespace cdda3d
{

void set_screen_streaming( const bool enabled )
{
    screen_streaming = enabled;
    doupdate();
}

} // namespace cdda3d

int wrefresh( WINDOW *win )
{
    wnoutrefresh( win );
    return doupdate();
}

int refresh()
{
    return wrefresh( stdscr );
}

void timeout( const int milliseconds )
{
    input_timeout_ms = milliseconds;
}

int getch()
{
    if( !ungot_keys.empty() ) {
        const int key = ungot_keys.back();
        ungot_keys.pop_back();
        return key;
    }
    return cdda3d::next_key( input_timeout_ms );
}

int wgetch( WINDOW * )
{
    return getch();
}

int ungetch( const int key )
{
    ungot_keys.push_back( key );
    return OK;
}
