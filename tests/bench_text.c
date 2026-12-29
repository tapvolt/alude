/* Synthetic relative workloads. Paint into ordinary memory, not a live screen. */
#include "cpu.h"
#include "render.h"
#include "presentation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>

#ifdef ALUDE_BENCH_68K
#include <proto/dos.h>
static unsigned long stamp(void)
{
    struct DateStamp now;
    DateStamp(&now);
    return (unsigned long)now.ds_Days * (1440UL * 3000UL) +
           now.ds_Minute * 3000UL + now.ds_Tick;
}
#else
static unsigned long stamp(void)
{
    return (unsigned long)clock();
}
#endif

static TextDisplay page;
static TextFrame frame;
static uint8_t planes[4][16000];
static uint8_t touched[TEXT_CELLS];
static unsigned long changed;

static void paint(void *ctx, unsigned col, unsigned row, uint8_t c,
                  uint8_t fg, uint8_t bg, uint8_t mask)
{
    (void)ctx;
    for (unsigned i = 0; i < 4; i++) {
        uint8_t *p = planes[i] + row*640 + col;
        unsigned ink = fg & (1u << i) ? 255 : 0;
        unsigned paper = bg & (1u << i) ? 255 : 0;
        for (unsigned y = 0; y < 8; y++) {
            unsigned dots = mask & (1u << y) ? 255 : text_font[c][y];
            *p = paper ^ (dots & (ink ^ paper));
            p += 80;
        }
    }
}

static void measure(const char *name, unsigned long start, unsigned n)
{
#ifdef ALUDE_BENCH_68K
    printf("%s %u iterations %lu painted %lu ticks (DOS)\n",name,n,changed,stamp()-start);
#else
    double ms = (double)(stamp()-start) * 1000.0 / CLOCKS_PER_SEC;
    printf("%-12s %u iterations, %lu painted, %.3f ms total\n",name,n,changed,ms);
#endif
    changed = 0;
}

int main(void)
{
    static uint8_t code[] = {0xeb,0xfe};
    GuestMemory map = {.bytes=code,sizeof code,0,sizeof code};
    Cpu cpu = {0};
    size_t limit = 200000;
    uint8_t value;
    unsigned long start = stamp();
    assert(cpu_run(&cpu,&map,&limit,&value)==CPU_BUDGET && !limit);
    measure("jmp",start,200000);
    text_reset(&page,0);
    printf("text=%lu snapshot=%lu planar=%lu\n",(unsigned long)sizeof page,
           (unsigned long)sizeof frame,(unsigned long)sizeof planes);
    unsigned frames = 300;
    page.start = 32;
    memset(page.bytes[0],0x41,4000);
    start = stamp();
    for (unsigned i=0; i<frames; i++)
        changed += text_render(&frame,&page,1,1,paint,NULL);
    measure("full",start,frames);
    start = stamp();
    for (unsigned i=0; i<frames; i++)
        changed += text_render(&frame,&page,0,1,paint,NULL);
    assert(!changed);
    measure("stable",start,frames);
    start = stamp();
    for (unsigned i=0; i<frames; i++) {
        page.bytes[0][2*i] ^= 1;
        changed += text_render(&frame,&page,0,1,paint,NULL);
    }
    assert(changed==frames);
    measure("one",start,frames);
    start = stamp();
    for (unsigned i=0; i<frames; i++) {
        page.bytes[0][2*i] ^= 1;
        touched[i] = 1;
        for (unsigned j=0; j<TEXT_CELLS; j++)
            if (touched[j]) {
                touched[j]=0;
                paint(NULL,j%80,j/80,page.bytes[0][2*j],1,4,0);
                ++changed;
            }
    }
    measure("dirty-list",start,frames);
    start = stamp();
    for (unsigned i=0; i<frames; i++) {
        assert(text_scroll(&page,0,0,79,24,1,0,7));
        text_locate(&page,0,0,24);
        text_repeat(&page,0,'A'+i%26,7,80);
        changed += text_render(&frame,&page,0,1,paint,NULL);
    }
    measure("scroll",start,frames);
    printf("last scanline byte %u\n",planes[0][15999]);
    return 0;
}
