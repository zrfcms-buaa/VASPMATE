#include "../../include/ssh_include/terminal.h"

#if defined(_WIN32) || defined(__MINGW32__)
    #include <windows.h>
    #include <io.h>
    #ifndef STDIN_FILENO
    #define STDIN_FILENO 0
    #endif
    #ifndef STDOUT_FILENO
    #define STDOUT_FILENO 1
    #endif
#else
    #include <sys/ioctl.h>
    #include <termios.h>
    #include <unistd.h>
#endif
namespace VASPMATE_SSH
{
Terminal::Terminal()
{
#if defined(_WIN32) || defined(__MINGW32__)
    orig_termios_.dummy = 0;
    orig_winsize_.ws_row = 24;
    orig_winsize_.ws_col = 80;
    orig_winsize_.ws_xpixel = 0;
    orig_winsize_.ws_ypixel = 0;
    get_window_size(orig_winsize_.ws_row, orig_winsize_.ws_col);
#else
    tcgetattr(STDIN_FILENO, &orig_termios_);
    ioctl(STDIN_FILENO, TIOCGWINSZ, &orig_winsize_);
#endif
}

Terminal::~Terminal()
{
    restore_terminal();
}

void Terminal::set_raw_mode()
{
#if defined(_WIN32) || defined(__MINGW32__)
    is_raw_mode_ = true;
#else
    termios raw = orig_termios_;
    raw.c_iflag &= ~(BRKINT | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    is_raw_mode_ = true;
#endif
}

void Terminal::restore_terminal()
{
#if defined(_WIN32) || defined(__MINGW32__)
    is_raw_mode_ = false;
#else
    if (is_raw_mode_)
    {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios_);
        is_raw_mode_ = false;
    }
#endif
}

void Terminal::get_window_size(int& rows, int& cols)
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(hOut, &csbi))
    {
        cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    }
    else
    {
        rows = 24;
        cols = 80;
    }
#else
    struct winsize ws;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0)
    {
        rows = ws.ws_row;
        cols = ws.ws_col;
    }
    else
    {
        rows = 24;
        cols = 80;
    }
#endif
}

#if defined(_WIN32) || defined(__MINGW32__)
void Terminal::get_window_size(unsigned short& rows, unsigned short& cols)
{
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
    cols = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    rows = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
}
#endif

bool Terminal::window_changed()
{
#if defined(_WIN32) || defined(__MINGW32__)
    struct winsize current;
    get_window_size(current.ws_row, current.ws_col);
    return (current.ws_row != orig_winsize_.ws_row || current.ws_col != orig_winsize_.ws_col);
#else
    struct winsize current;
    ioctl(STDIN_FILENO, TIOCGWINSZ, &current);
    return (current.ws_row != orig_winsize_.ws_row || current.ws_col != orig_winsize_.ws_col);
#endif
}
} // namespace VASPMATE_SSH