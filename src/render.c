#include "monitor.h"

#include <stdio.h>
#include <string.h>

struct glyph {
    uint16_t offset;
    int8_t x, y;
    uint8_t width, height, advance;
};
#include "font.h"

#define RGB(rgb) (((rgb) >> 8 & 0xf800) | ((rgb) >> 5 & 0x07e0) | ((rgb) >> 3 & 0x001f))
enum {
    INK = RGB(0x08121e), BAND = RGB(0x112131), RULE = RGB(0x22384a),
    TEXT = RGB(0xf4f9ff), SOFT = RGB(0xabc1d4), MINT = RGB(0x40efc6),
    BLUE = RGB(0x5ab5ff), GOLD = RGB(0xffc064), RED = RGB(0xff7168),
    VIOLET = RGB(0xb49aff)
};

static uint16_t blend(uint16_t bg, uint16_t fg, int alpha)
{
    int r = (fg >> 11) * alpha + (bg >> 11) * (256 - alpha);
    int g = ((fg >> 5) & 63) * alpha + ((bg >> 5) & 63) * (256 - alpha);
    int b = (fg & 31) * alpha + (bg & 31) * (256 - alpha);
    return (((r + 128) >> 8) << 11) | (((g + 128) >> 8) << 5) | ((b + 128) >> 8);
}

static void rect(Frame *f, int x, int y, int w, int h, uint16_t color)
{
    for (int row = y; row < y + h; ++row)
        for (int col = x; col < x + w; ++col)
            f->pixels[row][col] = color;
}

static int span(const struct glyph *font, const char *s)
{
    int width = 0;
    for (; *s; ++s)
        width += font[(unsigned char)*s & 127].advance;
    return width;
}

static int text(Frame *f, int x, int baseline, const struct glyph *font,
                const char *s, uint16_t color)
{
    for (; *s; ++s) {
        const struct glyph *g = &font[(unsigned char)*s & 127];
        const uint8_t *mask = coverage + g->offset;
        for (int j = 0; j < g->height; ++j) {
            for (int i = 0; i < g->width; ++i) {
                int col = x + g->x + i, row = baseline + g->y + j;
                int a = *mask++;
                if (a && (unsigned)col < WIDTH && (unsigned)row < HEIGHT) {
                    uint16_t *pixel = &f->pixels[row][col];
                    *pixel = blend(*pixel, color, a + (a == 255));
                }
            }
        }
        x += g->advance;
    }
    return x;
}

static void right(Frame *f, int x, int y, const struct glyph *font,
                  const char *s, uint16_t color)
{
    text(f, x - span(font, s), y, font, s, color);
}

static void header(Frame *f, const struct metrics *m)
{
    uint16_t link = *m->ip ? MINT : RED;
    rect(f, 0, 0, WIDTH, 26, BAND);
    rect(f, 0, 26, WIDTH, 1, RULE);
    /* Ethernet jack. */
    rect(f, 7, 7, 14, 12, link);
    rect(f, 9, 9, 10, 6, BAND);
    rect(f, 12, 15, 4, 2, BAND);
    for (int x = 11; x <= 17; x += 2)
        rect(f, x, 9, 1, 3, link);
    text(f, 27, 19, heading, *m->ip ? m->ip : "NO IPV4", TEXT);
    right(f, 233, 18, clockface, m->clock, SOFT);
}

static void chart(Frame *f, const int values[HISTORY])
{
    const int left = 75, bottom = 68, w = 87, height = 20;
    const int ranges[] = {20, 50, 100, 250, 500, 1000};
    int range = 0;
    for (int i = 0; i < HISTORY; ++i)
        while (values[i] > ranges[range] && ranges[range] < 1000)
            ++range;
    int scale = ranges[range];
    char label[16];
    snprintf(label, sizeof(label), "0-%d%%", scale / 10);
    text(f, left, 42, small, label, SOFT);
    snprintf(label, sizeof(label), "%ds", HISTORY - 1);
    right(f, left + w + 1, 42, small, label, SOFT);
    for (int y = bottom - height; y <= bottom; y += height / 2)
        for (int x = left; x <= left + w; x += 4)
            rect(f, x, y, 2, 1, RULE);

    int last = -1;
    for (int col = 0; col <= w; ++col) {
        int t = col * (HISTORY - 1), i = t / w, frac = t % w;
        int a = values[i], b = values[i + (frac != 0)];
        if (a < 0 || b < 0) {
            last = -1;
            continue;
        }
        int x = left + col;
        int y = bottom - ((a * (w - frac) + b * frac) * height + scale * w / 2) / (scale * w);
        for (int j = y; j <= bottom; ++j)
            f->pixels[j][x] = blend(INK, MINT, 20 + (bottom - j) * 4);
        if (last < 0)
            last = y;
        int start = y < last ? y : last, end = y > last ? y : last;
        rect(f, x, start - 1, 1, end - start + 2, MINT);
        last = y;
    }
    if (last >= 0) {
        rect(f, left + w - 2, last - 1, 5, 3, MINT);
        rect(f, left + w - 1, last - 2, 3, 5, MINT);
    }
}

static void number(char *buf, size_t size, int n, const char *suffix)
{
    if (n < 0)
        snprintf(buf, size, "--");
    else
        snprintf(buf, size, "%d%s", n, suffix);
}

static void processor(Frame *f, const struct metrics *m)
{
    char buf[16];
    text(f, 7, 42, body, "CPU", MINT);
    int load = m->cpu[HISTORY - 1];
    if (load >= 0 && load < 100)
        snprintf(buf, sizeof(buf), "%d.%d", load / 10, load % 10);
    else
        number(buf, sizeof(buf), load < 0 ? -1 : (load + 5) / 10, "");
    int end = text(f, 6, 68, large, buf, TEXT);
    text(f, end + 1, 68, heading, "%", MINT);
    chart(f, m->cpu);

    uint16_t heat = m->celsius >= 80 ? RED : GOLD;
    right(f, 233, 42, body, "TEMP", heat);
    number(buf, sizeof(buf), m->celsius, "");
    right(f, 215, 68, large, buf, m->celsius >= 80 ? RED : TEXT);
    rect(f, 216, 55, 4, 6, heat);
    rect(f, 215, 56, 6, 4, heat);
    rect(f, 217, 57, 2, 2, INK);
    text(f, 222, 68, heading, "C", heat);
}

static void gauge(Frame *f, int x, const char *label, int percent, uint16_t color)
{
    char buf[16];
    const int w = 105;
    number(buf, sizeof(buf), percent, "%");
    text(f, x, 91, body, label, SOFT);
    right(f, x + w, 91, body, buf, TEXT);
    rect(f, x, 96, w, 5, RULE);
    if (percent > 0)
        rect(f, x, 96, (w * percent + 50) / 100, 5, percent >= 90 ? RED : color);
}

static void rate(Frame *f, int x, double bytes, bool down)
{
    uint16_t color = down ? MINT : BLUE;
    rect(f, x + 4, 116, 2, 11, color);
    for (int i = 0; i < 5; ++i) {
        rect(f, x + i, down ? 121 + i : 120 - i, 2, 2, color);
        rect(f, x + 8 - i, down ? 121 + i : 120 - i, 2, 2, color);
    }

    char buf[24];
    const char *units[] = { "B/s", "KB/s", "MB/s", "GB/s" };
    unsigned unit = 0;
    while (bytes >= 999.5 && unit < 3) {
        bytes /= 1000;
        ++unit;
    }
    if (bytes < 0)
        strcpy(buf, "--");
    else if (unit && bytes < 9.95)
        snprintf(buf, sizeof(buf), "%.1f%s", bytes, units[unit]);
    else
        snprintf(buf, sizeof(buf), "%.0f%s", bytes, units[unit]);
    text(f, x + 14, 126, small, buf, TEXT);
}

static void footer(Frame *f, const struct metrics *m)
{
    rect(f, 0, 108, WIDTH, 27, BAND);
    rate(f, 7, m->rx, true);
    rate(f, 80, m->tx, false);
    rect(f, 151, 115, 1, 13, RULE);

    char buf[32];
    if (m->input == NO_RECEIVER) {
        unsigned minutes = m->uptime_minutes;
        snprintf(buf, sizeof(buf), "UP %uh%02u", minutes / 60, minutes % 60);
        right(f, 233, 126, small, buf, SOFT);
    } else {
        if (m->input == NO_SIGNAL)
            strcpy(buf, "NO INPUT");
        else
            snprintf(buf, sizeof(buf), "%ux%u", m->width, m->height);
        int x = 234 - span(small, buf);
        uint16_t color = m->input == STREAMING ? MINT : m->input == LOCKED ? GOLD : RED;
        rect(f, x - 7, 119, 3, 7, color);
        rect(f, x - 8, 120, 5, 5, color);
        rect(f, x - 9, 121, 7, 3, color);
        text(f, x, 126, small, buf, TEXT);
    }
}

void render(Frame *frame, const struct metrics *m)
{
    rect(frame, 0, 0, WIDTH, HEIGHT, INK);
    header(frame, m);
    processor(frame, m);
    gauge(frame, 7, "RAM", m->ram, BLUE);
    gauge(frame, 128, "DISK", m->disk, VIOLET);
    footer(frame, m);
}
