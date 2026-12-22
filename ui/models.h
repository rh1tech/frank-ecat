/*
 * frank-ecat — the family's machine for the welcome screen, in wireframe:
 * the computer with what stood beside it, and what moves (a tape's reels, a
 * floppy going in, the text on the screen).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

typedef struct {
    float mid_y, scale;   /* for wire_view */
} model_t;

/* The family's (ECAT_FAMILY) model, built with wire.h */
const model_t *model_build(const char *family);
/* what moves, at frame f */
void model_frame(int f);
