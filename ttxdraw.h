/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : ttxdraw.h                     =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

Draws a Teletext page into an ARGB pixel buffer, either from HTML text (one
line per row, colours as CSS classes, block graphics as U+F020-U+F07F; NOS)
or from a grid of cells filled by the provider. Plain C with no Amiga
dependencies.
*/

#ifndef __TTXDRAW_H__
#define __TTXDRAW_H__

#include <stddef.h>

#define TTX_COLS     40
#define TTX_ROWS     25
#define TTX_CELL_W   13
#define TTX_CELL_H   16
#define TTX_WIDTH    (TTX_COLS * TTX_CELL_W)   /* 520 */
#define TTX_HEIGHT   (TTX_ROWS * TTX_CELL_H)   /* 400 */

/* Called for every link (<a href="#123">) with its area in pixels */
typedef void (*ttx_linkfn)(void *userdata, int x1, int y1, int x2, int y2, int page);

/* Decodes the escapes of a JSON string body ('len' bytes, without the
   quotes) into 'dst', which must hold len + 1 bytes. \uXXXX becomes UTF-8.
   Returns the length of the NUL-terminated result. */
size_t ttx_json_unescape(const char *src, size_t len, char *dst);

/* Draws 'html' ('len' bytes of UTF-8) into 'argb', a TTX_WIDTH x TTX_HEIGHT
   buffer of 4 bytes (A, R, G, B) per pixel. 'linkfn' may be NULL. */
void ttx_render_html(const char *html, size_t len, unsigned char *argb, ttx_linkfn linkfn, void *userdata);


/* A page as a grid of cells, for providers that parse their own format.
   Fill it with ttx_page_clear() and the provider's data, then draw it. */

/* Teletext colours */
#define TTX_BLACK    0
#define TTX_RED      1
#define TTX_GREEN    2
#define TTX_YELLOW   3
#define TTX_BLUE     4
#define TTX_MAGENTA  5
#define TTX_CYAN     6
#define TTX_WHITE    7

/* Cell flags */
#define TTX_MOSAIC     0x01   /* 'cp' is a block graphics code, 0x20-0x7F */
#define TTX_SEPARATED  0x02   /* ...drawn as separated blocks */
#define TTX_DOUBLEW    0x04   /* Double width: covers the cell to the right too */
#define TTX_DOUBLEH    0x08   /* Double height: covers the cell below too; the
                                 whole row below is then not shown */
#define TTX_COVERED    0x10   /* Under a neighbour's double size: not drawn */
#define TTX_CONCEAL    0x20   /* Concealed: only the background is drawn */

struct ttx_cell
{
   unsigned int  cp;          /* Character (Unicode), or block graphics code */
   unsigned char fg, bg;      /* TTX_BLACK..TTX_WHITE */
   unsigned char flags;
};

struct ttx_page
{
   struct ttx_cell cell[TTX_ROWS][TTX_COLS];
};

/* Sets every cell to a white space on black */
void ttx_page_clear(struct ttx_page *pg);

/* Draws the page into 'argb' (as for ttx_render_html()) */
void ttx_page_draw(const struct ttx_page *pg, unsigned char *argb);

/* Reads one character at *pp, an HTML entity or UTF-8, and moves past it */
unsigned int ttx_next_char(const char **pp, const char *end);

#endif // __TTXDRAW_H__
