#include "monitor.h"
#include "panel.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;

static void stop(int sig)
{
    (void)sig;
    stopping = 1;
}

static void wait_until(struct timespec *next, unsigned seconds)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    next->tv_sec += seconds;
    /* Skip missed frames after a stall instead of sending a burst over SPI. */
    if (next->tv_sec < now.tv_sec ||
        (next->tv_sec == now.tv_sec && next->tv_nsec < now.tv_nsec)) {
        *next = now;
        next->tv_sec += seconds;
    }
    while (!stopping && clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, next, NULL) == EINTR)
        continue;
}

static void monitor(int fd)
{
    struct sampler state = {0};
    struct metrics m = {0};
    struct timespec next;
    Frame saved, frame, current;
    bool written = false;
    if (pread(fd, &saved, sizeof(saved), 0) != sizeof(saved)) {
        fprintf(stderr, "Unable to save panel contents\n");
        return;
    }
    for (int i = 0; i < HISTORY; i++)
        m.cpu[i] = -1;

    clock_gettime(CLOCK_MONOTONIC, &next);
    while (!stopping) {
        sample(&state, &m);
        render(&frame, &m);
        /* This fbtft driver schedules a full refresh for every write. */
        if (pwrite(fd, &frame, sizeof(frame), 0) != sizeof(frame)) {
            fprintf(stderr, "Panel write failed, scanning again\n");
            return;
        }
        written = true;
        wait_until(&next, 1);
    }

    /* Do not overwrite a later console update or another application's frame. */
    if (written && pread(fd, &current, sizeof(current), 0) == sizeof(current) &&
        !memcmp(&current, &frame, sizeof(frame)) &&
        pwrite(fd, &saved, sizeof(saved), 0) != sizeof(saved))
        fprintf(stderr, "Unable to restore panel contents\n");
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--check")) {
        int fd = find_panel(true);
        if (fd < 0) {
            fprintf(stderr, "No accessible Avaota A1 SPI panel found\n");
            return 1;
        }
        close(fd);
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "Usage: avaota-a1-monitor [--check]\n");
        return 2;
    }

    const struct sigaction sa = { .sa_handler = stop };
    if (sigaction(SIGINT, &sa, NULL) || sigaction(SIGTERM, &sa, NULL)) {
        perror("sigaction");
        return 1;
    }

    bool waiting = false;
    while (!stopping) {
        int fd = find_panel(false);
        if (fd >= 0) {
            monitor(fd);
            close(fd);
            waiting = false;
        } else if (!waiting) {
            fprintf(stderr, "Waiting for the Avaota A1 SPI panel\n");
            waiting = true;
        }
        if (!stopping) {
            struct timespec next;
            clock_gettime(CLOCK_MONOTONIC, &next);
            wait_until(&next, 5);
        }
    }
    return 0;
}
