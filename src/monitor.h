#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <net/if.h>
#include <netinet/in.h>

enum { WIDTH = 240, HEIGHT = 135, HISTORY = 51 };
typedef struct { uint16_t pixels[HEIGHT][WIDTH]; } Frame;

enum input_state { NO_RECEIVER, NO_SIGNAL, LOCKED, STREAMING };

/* Negative percentages and rates denote unavailable samples. */
struct metrics {
    char ip[INET_ADDRSTRLEN];
    char clock[9];
    int cpu[HISTORY];  /* Tenths of a percent, oldest first */
    int ram, disk, celsius;
    double rx, tx;
    unsigned uptime_minutes;
    enum input_state input;
    unsigned width, height;
};

struct sampler {
    uint64_t total, idle, rx, tx;
    double stamp;
    char interface[IF_NAMESIZE];
};

void sample(struct sampler *state, struct metrics *m);
void render(Frame *frame, const struct metrics *m);
