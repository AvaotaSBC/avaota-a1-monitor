#include "stats.h"

#include <arpa/inet.h>
#include <glob.h>
#include <ifaddrs.h>
#include <inttypes.h>
#include <limits.h>
#include <net/route.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

static bool read_line(const char *path, char *line, int size)
{
    FILE *f = fopen(path, "re");
    if (!f)
        return false;
    bool ok = fgets(line, size, f) != NULL;
    fclose(f);
    return ok;
}

static int used_scaled(uint64_t total, uint64_t free_count, double scale)
{
    if (!total || free_count > total)
        return -1;
    return (int)(scale * (total - free_count) / total + 0.5);
}

int cpu_load(struct sampler *state, const char *line)
{
    /* Guest time is already included in user and nice. */
    uint64_t total = 0, idle = 0;
    if (strncmp(line, "cpu ", 4))
        return -1;
    line += 4;
    for (int i = 0; i < 8; i++) {
        uint64_t value;
        int len;
        if (sscanf(line, "%" SCNu64 "%n", &value, &len) != 1)
            return -1;
        total += value;
        if (i == 3 || i == 4)
            idle += value;
        line += len;
    }
    int load = -1;
    if (state->total && total > state->total && idle >= state->idle)
        load = used_scaled(total - state->total, idle - state->idle, 1000);
    state->total = total;
    state->idle = idle;
    return load;
}

static int ram_usage(void)
{
    FILE *f = fopen("/proc/meminfo", "re");
    if (!f)
        return -1;
    char line[128];
    uint64_t total = 0, available = UINT64_MAX;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "MemTotal: %" SCNu64, &total) == 1)
            continue;
        if (sscanf(line, "MemAvailable: %" SCNu64, &available) == 1)
            break;
    }
    fclose(f);
    return used_scaled(total, available, 100);
}

static int cpu_temperature(void)
{
    glob_t zones = {0};
    int hottest = -1;
    if (!glob("/sys/class/thermal/thermal_zone*/type", GLOB_NOSORT, NULL, &zones)) {
        for (size_t i = 0; i < zones.gl_pathc; ++i) {
            char *path = zones.gl_pathv[i], buf[80];
            if (!read_line(path, buf, sizeof(buf)) || strncmp(buf, "cpu", 3))
                continue;
            memcpy(strrchr(path, '/') + 1, "temp", 4);
            int value;
            if (read_line(path, buf, sizeof(buf)) && sscanf(buf, "%d", &value) == 1 &&
                value >= 0 && value <= 150000 && value > hottest)
                hottest = value;
        }
    }
    globfree(&zones);
    return hottest < 0 ? -1 : (hottest + 500) / 1000;
}

static void default_route(char name[IF_NAMESIZE])
{
    FILE *f = fopen("/proc/net/route", "re");
    if (!f)
        return;
    char buf[512], iface[IF_NAMESIZE];
    unsigned best = UINT_MAX, dest, flags, metric, mask;
    while (fgets(buf, sizeof(buf), f)) {
        if (sscanf(buf, "%15s %x %*x %x %*u %*u %u %x", iface, &dest, &flags,
                   &metric, &mask) == 5 && !dest && !mask && (flags & RTF_UP) &&
            !(flags & RTF_REJECT) && metric < best) {
            strcpy(name, iface);
            best = metric;
        }
    }
    fclose(f);
}

static bool counter(const char *name, const char *field, uint64_t *value)
{
    char path[128], line[64];
    snprintf(path, sizeof(path), "/sys/class/net/%s/statistics/%s_bytes", name, field);
    return read_line(path, line, sizeof(line)) && sscanf(line, "%" SCNu64, value) == 1;
}

void network_rates(struct sampler *state, struct metrics *m, const char *name,
                   double now, uint64_t rx, uint64_t tx)
{
    double dt = now - state->stamp;
    if (!strcmp(state->interface, name) && dt > 0 && rx >= state->rx && tx >= state->tx) {
        m->rx = (rx - state->rx) / dt;
        m->tx = (tx - state->tx) / dt;
    } else {
        m->rx = m->tx = -1;
    }
    state->rx = rx;
    state->tx = tx;
    state->stamp = now;
    snprintf(state->interface, sizeof(state->interface), "%s", name);
}

static void network(struct sampler *state, struct metrics *m, double now)
{
    char preferred[IF_NAMESIZE] = "";
    struct ifaddrs *list;
    m->ip[0] = 0;
    m->rx = m->tx = -1;
    if (getifaddrs(&list) < 0) {
        state->interface[0] = 0;
        return;
    }
    default_route(preferred);
    const struct ifaddrs *chosen = NULL;
    for (const struct ifaddrs *it = list; it; it = it->ifa_next) {
        if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET ||
            !(it->ifa_flags & IFF_UP) || !(it->ifa_flags & IFF_RUNNING) ||
            (it->ifa_flags & IFF_LOOPBACK))
            continue;
        if (!strcmp(it->ifa_name, preferred)) {
            chosen = it;
            break;
        }
        /* Prefer a physical LAN to a container bridge on isolated networks. */
        char path[128];
        snprintf(path, sizeof(path), "/sys/class/net/%s/device", it->ifa_name);
        if (!chosen && !access(path, F_OK))
            chosen = it;
    }
    uint64_t rx, tx;
    if (chosen) {
        const struct sockaddr_in *addr = (const struct sockaddr_in *)chosen->ifa_addr;
        inet_ntop(AF_INET, &addr->sin_addr, m->ip, sizeof(m->ip));
    }
    if (chosen && counter(chosen->ifa_name, "rx", &rx) && counter(chosen->ifa_name, "tx", &tx))
        network_rates(state, m, chosen->ifa_name, now, rx, tx);
    else
        state->interface[0] = 0;
    freeifaddrs(list);
}

/* The vendor LT6911C driver publishes its last sample in sysfs. No V4L2 opens. */
void parse_input(struct metrics *m, const char *line)
{
    int error, read_error;
    unsigned streaming, width, height, clock_hz;
    const char *status = strstr(line, " streaming=");
    m->input = NO_RECEIVER;
    if (!status || sscanf(line, "input_error=%d read_error=%d", &error, &read_error) != 2 ||
        sscanf(status, " streaming=%u raw=%ux%u pixelclock=%u",
               &streaming, &width, &height, &clock_hz) != 4)
        return;
    m->input = NO_SIGNAL;
    if (error || read_error || !clock_hz || !width || !height || width > 9999 || height > 9999)
        return;
    m->input = streaming ? STREAMING : LOCKED;
    m->width = width;
    m->height = height;
}

static void input_status(struct metrics *m)
{
    glob_t files = {0};
    char line[512];
    m->input = NO_RECEIVER;
    if (!glob("/sys/bus/i2c/drivers/lt6911c_mipi/*-*/signal_debug", 0, NULL, &files) &&
        read_line(files.gl_pathv[0], line, sizeof(line)))
        parse_input(m, line);
    globfree(&files);
}

void sample(struct sampler *state, struct metrics *m)
{
    struct timespec now;
    struct statvfs fs;
    char line[512];
    time_t wall = time(NULL);
    struct tm local;
    localtime_r(&wall, &local);
    strftime(m->clock, sizeof(m->clock), "%H:%M:%S", &local);
    clock_gettime(CLOCK_BOOTTIME, &now);
    m->uptime_minutes = now.tv_sec / 60;
    network(state, m, now.tv_sec + now.tv_nsec / 1e9);
    memmove(m->cpu, m->cpu + 1, (HISTORY - 1) * sizeof(int));
    m->cpu[HISTORY - 1] = read_line("/proc/stat", line, sizeof(line)) ? cpu_load(state, line) : -1;
    m->ram = ram_usage();
    m->disk = statvfs("/", &fs) ? -1 : used_scaled(fs.f_blocks, fs.f_bfree, 100);
    m->celsius = cpu_temperature();
    input_status(m);
}
