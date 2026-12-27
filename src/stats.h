#pragma once

#include "monitor.h"

int cpu_load(struct sampler *state, const char *line);
void network_rates(struct sampler *state, struct metrics *m, const char *name,
                   double now, uint64_t rx, uint64_t tx);
void parse_input(struct metrics *m, const char *line);
