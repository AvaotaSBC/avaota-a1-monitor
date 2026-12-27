#include "panel.h"
#include "stats.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

static void put(int dir, const char *name, const char *s, size_t n)
{
    int fd = openat(dir, name, O_CREAT | O_TRUNC | O_WRONLY, 0600);
    assert(fd >= 0);
    assert(write(fd, s, n) == (ssize_t)n);
    assert(!close(fd));
}

static void test_identity(void)
{
    char temp[] = "/tmp/avaota-a1-test.XXXXXX";
    assert(mkdtemp(temp));
    int d = open(temp, O_DIRECTORY | O_RDONLY);
    dev_t dev;
    assert(d >= 0 && !panel_identity(d, &dev));
    assert(!mkdirat(d, "device", 0700));
    assert(!mkdirat(d, "device/of_node", 0700));
    const char compat[] = "device/of_node/compatible";
    const char list[] = "vendor,display\0avaota,a1-tft114";
    const char other[] = "avaota,a1-tft114-extra";
    const char id[] = "avaota-st7789\n";
    put(d, "dev", "29:3\n", 5);
    put(d, "name", "simpledrm\n", 10);
    put(d, compat, list, sizeof(list));
    assert(!symlinkat("../../bus/spi/drivers/avaota-st7789", d, "device/driver"));
    assert(!panel_identity(d, &dev));
    put(d, "name", id, sizeof(id) - 1);
    assert(panel_identity(d, &dev) && dev == makedev(29, 3));
    put(d, compat, other, sizeof(other));
    assert(!panel_identity(d, &dev));
    put(d, compat, list, sizeof(list) - 1);
    assert(!panel_identity(d, &dev));
    put(d, compat, list, sizeof(list));
    put(d, "dev", "226:0\n", 6);
    assert(!panel_identity(d, &dev));
    put(d, "dev", "29:3\n", 5);
    assert(!unlinkat(d, "device/driver", 0));
    assert(!symlinkat("../../bus/platform/drivers/avaota-st7789", d, "device/driver"));
    assert(!panel_identity(d, &dev));
    assert(!unlinkat(d, compat, 0));
    assert(!unlinkat(d, "device/driver", 0));
    assert(!unlinkat(d, "device/of_node", AT_REMOVEDIR));
    assert(!unlinkat(d, "device", AT_REMOVEDIR));
    assert(!unlinkat(d, "name", 0));
    assert(!unlinkat(d, "dev", 0));
    close(d);
    assert(!rmdir(temp));
}

static void test_format(void)
{
    struct fb_fix_screeninfo fix = {
        .id = "avaota-st7789", .type = FB_TYPE_PACKED_PIXELS,
        .visual = FB_VISUAL_TRUECOLOR, .line_length = 480, .smem_len = 64800
    };
    struct fb_var_screeninfo var = {
        .xres = 240, .yres = 135, .xres_virtual = 240, .yres_virtual = 135,
        .bits_per_pixel = 16, .nonstd = 1,
        .red = {11, 5, 0}, .green = {5, 6, 0}, .blue = {0, 5, 0}
    };
    assert(panel_format(&fix, &var));
    var.red.offset = 0;
    var.blue.offset = 11;
    assert(!panel_format(&fix, &var));
    var.red.offset = 11;
    var.blue.offset = 0;
    var.xres = 1920;
    assert(!panel_format(&fix, &var));
    var.xres = 240;
    fix.line_length = 512;
    assert(!panel_format(&fix, &var));
    fix.line_length = 480;
    fix.smem_len--;
    assert(!panel_format(&fix, &var));
    fix.smem_len++;
    strcpy(fix.id, "drmfb");
    assert(!panel_format(&fix, &var));
}

static void test_stats(void)
{
    struct sampler s = {0};
    struct metrics m = {0};
    assert(cpu_load(&s, "cpu 20 0 10 60 10 0 0 0 10 0") == -1);
    assert(cpu_load(&s, "cpu 35 0 15 135 15 0 0 0 14 0") == 200);
    assert(cpu_load(&s, "cpu 35 0 15 135 15 0 0 0 14 0") == -1);
    assert(cpu_load(&s, "cpu 1 2 3 4 5 6 7 8") == -1);
    assert(cpu_load(&s, "cpu0 1 2 3 4 5 6 7 8") == -1);
    network_rates(&s, &m, "eth1", 100, 700, 1200);
    assert(m.rx < 0 && m.tx < 0);
    network_rates(&s, &m, "eth1", 102, 1000, 1800);
    assert(m.rx == 150 && m.tx == 300);
    network_rates(&s, &m, "wlan0", 103, 1200, 2000);
    assert(m.rx < 0 && m.tx < 0);
    network_rates(&s, &m, "wlan0", 104, 20, 30);
    assert(m.rx < 0 && m.tx < 0);

    parse_input(&m, "input_error=0 read_error=0 gpio=0 streaming=1 raw=1920x1080 pixelclock=148498666");
    assert(m.input == STREAMING && m.width == 1920 && m.height == 1080);
    parse_input(&m, "input_error=0 read_error=0 streaming=0 raw=3840x2160 pixelclock=297000000");
    assert(m.input == LOCKED && m.width == 3840 && m.height == 2160);
    parse_input(&m, "input_error=-67 read_error=0 streaming=1 raw=1920x1080 pixelclock=148500000");
    assert(m.input == NO_SIGNAL);
    parse_input(&m, "unavailable");
    assert(m.input == NO_RECEIVER);
}

static void test_screen(void)
{
    Frame a, b;
    assert(sizeof(Frame) == 64800);
    struct metrics m = {
        .clock = "23:59:59", .ip = "255.255.255.255", .input = STREAMING,
        .width = 3840, .height = 2160, .rx = 999000000, .tx = 999000,
        .ram = 100, .disk = 100, .celsius = 105
    };
    for (int i = 0; i < HISTORY; ++i)
        m.cpu[i] = i % 2 ? 0 : 1000;
    render(&a, &m);
    render(&b, &m);
    assert(!memcmp(&a, &b, sizeof(a)));
    strcpy(m.clock, "00:00:00");
    render(&b, &m);
    assert(memcmp(&a, &b, sizeof(a)));
    assert(!memcmp(a.pixels[27], b.pixels[27], sizeof(a.pixels[0]) * (HEIGHT - 27)));
    m = (struct metrics){.ram = -1, .disk = -1, .celsius = -1, .rx = -1, .tx = -1};
    for (int i = 0; i < HISTORY; ++i)
        m.cpu[i] = -1;
    render(&a, &m);
    assert(memcmp(&a, &b, sizeof(a)));
    m.input = NO_SIGNAL;
    render(&b, &m);
    assert(memcmp(&a, &b, sizeof(a)));
}

int main(void)
{
    test_identity();
    test_format();
    test_stats();
    test_screen();
    puts("Panel, sampling and rendering tests passed.");
    return 0;
}
