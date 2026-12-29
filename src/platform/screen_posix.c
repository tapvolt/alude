#define _POSIX_C_SOURCE 200809L
#include "presentation.h"
#include "render.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>

static struct termios saved;
static int terminal, first, pending = -1;
static FILE *ui;
static TextFrame frame;
static unsigned long last;
static const TextDisplay *visible;

int screen_interactive(int output)
{
    return isatty(output ? STDOUT_FILENO : STDIN_FILENO);
}

void screen_idle(void)
{
    struct timespec t = {0, 10000000};
    nanosleep(&t, NULL);
}

int screen_live(void)
{
    return terminal;
}

int screen_open(void)
{
    pending = -1;
    first = 1;
    ui = screen_interactive(1) ? stdout : stderr;
    terminal = screen_interactive(0) && isatty(fileno(ui));
    if (terminal) {
        if (tcgetattr(0, &saved))
            return 0;
        struct termios raw = saved;
        raw.c_lflag &= ~(ICANON | ECHO | ISIG);
        raw.c_iflag &= ~(ICRNL | IXON);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(0, TCSANOW, &raw))
            return 0;
        fputs("\033[?1049h\033[?25l",ui);
        fflush(ui);
    }
    return 1;
}

static void paint(void *ctx, unsigned x, unsigned y, uint8_t ch,
                  uint8_t fg, uint8_t bg, uint8_t cursor)
{
    static const unsigned colors[] = {0,4,2,6,1,5,3,7};
    (void)ctx;
    fprintf(ui, "\033[%u;%uH\033[0;%u;%u%sm",y+1,x+1,(fg&8?90:30)+colors[fg&7],
           (bg&8?100:40)+colors[bg&7],cursor?";7":"");
    if (ch >= 176 && ch <= 223) {
        static const char *const lines[] = {
            "░","▒","▓","│","┤","╡","╢","╖","╕","╣","║","╗","╝","╜","╛","┐",
            "└","┴","┬","├","─","┼","╞","╟","╚","╔","╩","╦","╠","═","╬","╧",
            "╨","╤","╥","╙","╘","╒","╓","╫","╪","┘","┌","█","▄","▌","▐","▀"
        };
        fputs(lines[ch-176],ui);
    } else
        fputc(ch >= 32 && ch < 127 ? ch : ' ', ui);
}

void screen_present(const TextDisplay *d, int force)
{
    if (!terminal)
        return;
    visible = d;
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t))
        return;
    unsigned long ms = (unsigned long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
    if (!first && !force && ms - last < 40)
        return;
    last = ms;
    if (text_render(&frame,d,first,force || !(ms / 500 % 2),paint,NULL))
        fflush(ui);
    first = 0;
}

void screen_close(void)
{
    if (terminal) {
        tcsetattr(0,TCSANOW,&saved);
        fputs("\033[0m\033[?25h\033[?1049l",ui);
        fflush(ui);
        terminal = 0;
        visible = NULL;
    }
}

static int next(int ms)
{
    if (pending >= 0) {
        int ch = pending;
        pending = -1;
        return ch;
    }
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(0,&readfds);
    struct timeval timeout = {0, ms < 0 ? 0 : ms*1000};
    int rc = select(1,&readfds,NULL,NULL,ms<0 ? NULL : &timeout);
    uint8_t ch;
    if (rc < 0) return -2;
    if (!rc) return -1;
    return read(0,&ch,1)==1 ? ch : -2;
}

/* Headless tests use the same input decoder with no terminal escapes on output. */
int screen_poll(int wait, uint16_t *word, uint8_t *mods)
{
    static const char keys[] = "  1234567890-=\b\tqwertyuiop[]\r asdfghjkl;'\x60 \\zxcvbnm,./";
    *mods = 0;
    int ch;
    if (wait && terminal) {
        do {
            ch = next(100);
            if (visible)
                screen_present(visible, 0);
        } while (ch == -1);
    } else
        ch = next(wait ? -1 : 0);
    if (ch < 0)
        return wait || (ch == -2 && terminal) ? -1 : 0;
    if (ch == 3) {
        return -1;
    }
    if (ch == 27) {
        int prefix = next(25);
        if (prefix == '[' || prefix == 'O') {
            int a = next(25);
            unsigned scan = 0;
            switch (a) {
            case 'A': scan=72; break;
            case 'B': scan=80; break;
            case 'C': scan=77; break;
            case 'D': scan=75; break;
            case 'H': scan=71; break;
            case 'F': scan=79; break;
            default:
                if (a >= 'P' && a <= 'S') scan=59+a-'P';
                else if (a >= '1' && a <= '6') {
                    static const uint8_t nav[] = {71,82,83,79,73,81};
                    int b = next(25);
                    if (b == '~') scan=nav[a-'1'];
                    else if (a <= '2' && b >= '0' && b <= '9' && next(25)=='~') {
                        int number = (a-'0')*10+b-'0';
                        static const uint8_t fn[] = {59,60,61,62,63,0,64,65,66,67,68};
                        if (number>=11 && number<=21) scan=fn[number-11];
                    }
                }
            }
            if (scan) {
                *word = scan << 8;
                return 1;
            }
        } else if (prefix >= 0)
            pending = prefix;
        *word = 0x011b;
        return 1;
    }
    if (ch == 127) ch=8;
    if (ch == 10) ch=13;
    int lower = ch;
    if (ch >= 'A' && ch <= 'Z') {
        *mods = 2;
        lower += 32;
    } else if (ch == ' ') {
        *word = 0x3920;
        return 1;
    } else if (ch>0 && ch<27 && ch!=8 && ch!=9 && ch!=13) {
        *mods = 4;
        lower += 96;
    }
    unsigned scan = 0;
    for (unsigned i=2; i<sizeof keys-1; i++)
        if (keys[i]==lower) { scan=i; break; }
    *word = (scan << 8) | ch;
    return 1;
}
