// Made by insert/tools/insert_face.py: do not edit.
#pragma once
enum { IF_ROWS = 8, IF_CUR_ROW = 3 };
// the list's slider: its bar from y0 to y1 (1024ths of a pixel), moved and scaled by the code
enum { IF_SLIDE_TOP = 36864, IF_SLIDE_BOT = 214016 };
// each card's amount bar: x, y, width (pixels)
static const short IF_BAR[2][3] = { { 104, 137, 78 }, { 346, 137, 78 } };
// the track numbers: the middle of each figure (x) and the line of its mark (y), four and eight tracks
static const short IF_MID4[4] = { 22, 56, 90, 124 };
static const short IF_MID8[8] = { 20, 47, 74, 101, 140, 167, 194, 221 };
enum { IF_MARK4_Y = 37, IF_MARK8_Y = 34, IF_NAME_ROOM = 192 };
enum { IF_FX_W = 15, IF_FX_H = 12 };
static const unsigned char IF_FX[IF_FX_W * IF_FX_H] = {
      0,   0,  95,  78,  78,  78,  24,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0, 228, 255, 255, 255,  78,   0,   0,   0,   0,   0,   0,   0,   0,
      0, 126, 255, 141,  78,  78,  24,   0,   0,   0,   0,   0,   0,   0,   0,
      0, 228, 228,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    200, 241, 241, 200, 200, 156,   0, 171, 171,   0,   0,   0,   0, 171, 171,
    200, 241, 241, 200, 200, 156,   0, 171, 255, 126,   0,   0, 126, 255, 171,
      0, 200, 200,   0,   0,   0,   0,   0, 171, 255, 111, 111, 255, 171,   0,
      0, 200, 200,   0,   0,   0,   0,   0,   0, 171, 255, 255, 171,   0,   0,
      0, 200, 200,   0,   0,   0,   0,   0,   0,  95, 255, 255,  95,   0,   0,
      0, 200, 200,   0,   0,   0,   0,   0,  61, 241, 214, 214, 241,  61,   0,
      0, 200, 200,   0,   0,   0,   0,  61, 241, 214,  24,  24, 214, 241,  61,
      0, 200, 200,   0,   0,   0,   0, 228, 241,  44,   0,   0,  44, 241, 228,
};
