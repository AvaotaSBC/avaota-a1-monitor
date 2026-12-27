#include "monitor.h"
#include "panel.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/major.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define DRIVER "avaota-st7789"
#define COMPATIBLE "avaota,a1-tft114"

static ssize_t attribute(int dir, const char *name, char *buf, size_t size)
{
    int fd = openat(dir, name, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    ssize_t n = read(fd, buf, size - 1);
    close(fd);
    if (n <= 0 || (size_t)n == size - 1)
        return -1;
    buf[n] = 0;
    return n;
}

bool panel_identity(int sysdir, dev_t *device)
{
    char buf[512];
    unsigned maj, min;
    if (attribute(sysdir, "name", buf, sizeof(buf)) < 0 || strcmp(buf, DRIVER "\n"))
        return false;
    if (attribute(sysdir, "dev", buf, sizeof(buf)) < 0 ||
        sscanf(buf, "%u:%u", &maj, &min) != 2 || maj != FB_MAJOR)
        return false;

    const char suffix[] = "/bus/spi/drivers/" DRIVER;
    ssize_t n = readlinkat(sysdir, "device/driver", buf, sizeof(buf));
    if (n < (ssize_t)strlen(suffix) || n == sizeof(buf) ||
        memcmp(buf + n - strlen(suffix), suffix, strlen(suffix)))
        return false;

    /* The device tree stores a list of complete NUL-terminated strings. */
    n = attribute(sysdir, "device/of_node/compatible", buf, sizeof(buf));
    if (n < 1 || buf[n - 1])
        return false;
    for (char *p = buf; p < buf + n; p += strlen(p) + 1) {
        if (!strcmp(p, COMPATIBLE)) {
            *device = makedev(maj, min);
            return true;
        }
    }
    return false;
}

static bool channel(struct fb_bitfield field, unsigned offset, unsigned bits)
{
    return field.offset == offset && field.length == bits && !field.msb_right;
}

bool panel_format(const struct fb_fix_screeninfo *fix, const struct fb_var_screeninfo *var)
{
    /* fbtft reports nonstd=1 even for its native packed RGB565 layout. */
    return !strncmp(fix->id, DRIVER, sizeof(fix->id)) &&
           fix->type == FB_TYPE_PACKED_PIXELS && fix->visual == FB_VISUAL_TRUECOLOR &&
           fix->line_length == WIDTH * 2 && fix->smem_len >= sizeof(Frame) &&
           var->xres == WIDTH && var->yres == HEIGHT &&
           var->xres_virtual == WIDTH && var->yres_virtual == HEIGHT &&
           !var->xoffset && !var->yoffset && !var->rotate && !var->grayscale &&
           var->bits_per_pixel == 16 && !var->transp.length &&
           channel(var->red, 11, 5) && channel(var->green, 5, 6) && channel(var->blue, 0, 5);
}

static int open_panel(const char *name, dev_t device, bool check_only)
{
    struct stat st;
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    char path[NAME_MAX + 6];
    snprintf(path, sizeof(path), "/dev/%s", name);
    if (lstat(path, &st) || !S_ISCHR(st.st_mode) || st.st_rdev != device)
        return -1;

    int fd = open(path, (check_only ? O_RDONLY : O_RDWR) | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return -1;
    }
    if (fstat(fd, &st) || !S_ISCHR(st.st_mode) || st.st_rdev != device ||
        ioctl(fd, FBIOGET_FSCREENINFO, &fix) || ioctl(fd, FBIOGET_VSCREENINFO, &var) ||
        !panel_format(&fix, &var)) {
        fprintf(stderr, "%s: device or pixel format mismatch\n", path);
        close(fd);
        return -1;
    }
    if (!check_only && flock(fd, LOCK_EX | LOCK_NB)) {
        fprintf(stderr, "%s: cannot lock panel: %s\n", path, strerror(errno));
        close(fd);
        return -1;
    }
    fprintf(stderr, "%s: %s, %dx%d RGB565\n", path, DRIVER, WIDTH, HEIGHT);
    return fd;
}

int find_panel(bool check_only)
{
    DIR *graphics = opendir("/sys/class/graphics");
    if (!graphics)
        return -1;
    int fd = -1;
    struct dirent *entry;
    while (fd < 0 && (entry = readdir(graphics))) {
        const char *name = entry->d_name;
        if (strncmp(name, "fb", 2) || !name[2] || name[2 + strspn(name + 2, "0123456789")])
            continue;
        int dir = openat(dirfd(graphics), name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dir < 0)
            continue;
        dev_t device;
        if (panel_identity(dir, &device))
            fd = open_panel(name, device, check_only);
        close(dir);
    }
    closedir(graphics);
    return fd;
}
