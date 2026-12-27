#pragma once

#include <linux/fb.h>
#include <stdbool.h>
#include <sys/types.h>

bool panel_identity(int sysdir, dev_t *device);
bool panel_format(const struct fb_fix_screeninfo *fix, const struct fb_var_screeninfo *var);
int find_panel(bool check_only);
