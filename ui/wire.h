/*
 * frank-ecat — a wireframe model: points in groups (a part of the model, with
 * its own place and turn), edges between them, drawn turned and in
 * perspective into ui_back, anti-aliased, each frame's edges erased first.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "theme.h"

/* the drawing's inks: 16-step ramps from the sheet's black */
#define W_INK ART_BASE          /* black */
#define W_RED (ART_BASE + 16)
#define W_BLUE (ART_BASE + 32)  /* what a screen shows */

/* a new model */
void wire_begin(void);
/* the points after this are a part of its own: at x, y, z, turned about the
 * vertical by yaw */
int wire_part(float x, float y, float z, float yaw);
void wire_part_move(int part, float x, float y, float z);
/* the edges after this: n levels fainter; seen from that frame on */
void wire_dim(int n);
void wire_from(int frame);

int wire_v(float x, float y, float z);
/* a point moved, in its part */
void wire_set(int v, float x, float y, float z);
void wire_e(int a, int b, uint8_t ink);
void wire_quad(int a, int b, int c, int d, uint8_t ink);
void wire_box(float x0, float x1, float y0, float y1, float z0, float z1, uint8_t ink);
/* a rectangle facing the front, at z; its first point */
int wire_front(float x0, float x1, float y0, float y1, float z, uint8_t ink);
/* one lying flat, at y */
int wire_flat(float x0, float x1, float z0, float z1, float y, uint8_t ink);
/* an n-sided ring, lying flat at y, or facing the front at z */
int wire_ring_flat(float x, float y, float z, float r, int n, uint8_t ink);
int wire_ring_front(float x, float y, float z, float r, int n, uint8_t ink);

typedef struct {
    int x0, y0, x1, y1;
} wire_box_t;
/* where the model may draw (nothing else is there), and its middle: the
 * height mid_y at cx, cy; scale: pixels a unit at the middle */
void wire_view(wire_box_t area, int cx, int cy, float mid_y, float scale);
/* Frame f into ui_back; the box that changed there */
wire_box_t wire_draw(int f, float yaw, float pitch);
