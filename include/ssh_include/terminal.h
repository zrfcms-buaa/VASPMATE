#pragma once
#ifndef _SSH_TERMINAL_
#define _SSH_TERMINAL_

#include <unistd.h>
#include <vector>
#include <string>

#if defined(__MINGW32__) || defined(_WIN32)
namespace VASPMATE_SSH
{

    struct termios
    {
        int dummy;
    };

    struct winsize
    {
        unsigned short ws_row;
        unsigned short ws_col;
        unsigned short ws_xpixel;
        unsigned short ws_ypixel;
    };

}
#include <conio.h>
#else
#include <termios.h>
#include <sys/ioctl.h>


namespace VASPMATE_SSH
{
    using ::termios;
    using ::winsize;
}

#endif

namespace VASPMATE_SSH
{
    class Terminal
    {
    public:
        Terminal();
        ~Terminal();

        void set_raw_mode();
        void restore_terminal();
        void get_window_size(int& rows, int& cols);
    #if defined(__MINGW32__) || defined(_WIN32)
        void get_window_size(unsigned short& rows, unsigned short& cols);
    #endif
        bool window_changed();

    private:
        struct termios orig_termios_;
        struct winsize orig_winsize_;
        bool is_raw_mode_ = false;
    };
}

#endif // _SSH_TERMINAL_