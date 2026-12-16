/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : ttxdraw.c                     =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-
*/

#include <string.h>
#include <stdlib.h>

#include "ttxdraw.h"
#include "ttxfont.h"

#define COL_BLACK  0
#define COL_WHITE  7
#define STACK_MAX  16

/* Teletext colours, in the usual order */
static const char *colour_names[8] = { "black", "red", "green", "yellow", "blue", "magenta", "cyan", "white" };
static const unsigned char colour_rgb[8][3] =
{
   { 0x00, 0x00, 0x00 }, { 0xFF, 0x00, 0x00 }, { 0x00, 0xFF, 0x00 }, { 0xFF, 0xFF, 0x00 },
   { 0x00, 0x00, 0xFF }, { 0xFF, 0x00, 0xFF }, { 0x00, 0xFF, 0xFF }, { 0xFF, 0xFF, 0xFF },
};

/* HTML named entities that can occur (Latin-1 plus the basic ones), sorted */
static const struct { const char *name; unsigned short cp; } entities[] =
{
   {"AElig",0xC6}, {"Aacute",0xC1}, {"Acirc",0xC2}, {"Agrave",0xC0}, {"Aring",0xC5},
   {"Atilde",0xC3}, {"Auml",0xC4}, {"Ccedil",0xC7}, {"ETH",0xD0}, {"Eacute",0xC9}, {"Ecirc",0xCA},
   {"Egrave",0xC8}, {"Euml",0xCB}, {"Iacute",0xCD}, {"Icirc",0xCE}, {"Igrave",0xCC}, {"Iuml",0xCF},
   {"Ntilde",0xD1}, {"Oacute",0xD3}, {"Ocirc",0xD4}, {"Ograve",0xD2}, {"Oslash",0xD8},
   {"Otilde",0xD5}, {"Ouml",0xD6}, {"THORN",0xDE}, {"Uacute",0xDA}, {"Ucirc",0xDB},
   {"Ugrave",0xD9}, {"Uuml",0xDC}, {"Yacute",0xDD}, {"aacute",0xE1}, {"acirc",0xE2},
   {"acute",0xB4}, {"aelig",0xE6}, {"agrave",0xE0}, {"amp",0x26}, {"apos",0x27}, {"aring",0xE5},
   {"atilde",0xE3}, {"auml",0xE4}, {"brvbar",0xA6}, {"ccedil",0xE7}, {"cedil",0xB8}, {"cent",0xA2},
   {"copy",0xA9}, {"curren",0xA4}, {"deg",0xB0}, {"divide",0xF7}, {"eacute",0xE9}, {"ecirc",0xEA},
   {"egrave",0xE8}, {"eth",0xF0}, {"euml",0xEB}, {"frac12",0xBD}, {"frac14",0xBC}, {"frac34",0xBE},
   {"gt",0x3E}, {"iacute",0xED}, {"icirc",0xEE}, {"iexcl",0xA1}, {"igrave",0xEC}, {"iquest",0xBF},
   {"iuml",0xEF}, {"laquo",0xAB}, {"lt",0x3C}, {"macr",0xAF}, {"micro",0xB5}, {"middot",0xB7},
   {"nbsp",0xA0}, {"not",0xAC}, {"ntilde",0xF1}, {"oacute",0xF3}, {"ocirc",0xF4}, {"ograve",0xF2},
   {"ordf",0xAA}, {"ordm",0xBA}, {"oslash",0xF8}, {"otilde",0xF5}, {"ouml",0xF6}, {"para",0xB6},
   {"plusmn",0xB1}, {"pound",0xA3}, {"quot",0x22}, {"raquo",0xBB}, {"reg",0xAE}, {"sect",0xA7},
   {"shy",0xAD}, {"sup1",0xB9}, {"sup2",0xB2}, {"sup3",0xB3}, {"szlig",0xDF}, {"thorn",0xFE},
   {"times",0xD7}, {"uacute",0xFA}, {"ucirc",0xFB}, {"ugrave",0xF9}, {"uml",0xA8}, {"uuml",0xFC},
   {"yacute",0xFD}, {"yen",0xA5}, {"yuml",0xFF},
};

struct Style
{
   unsigned char fg, bg;
};


/*=----------------------------- FillCell() ----------------------------------*
 * Fills w x h pixels at x, y (relative to the cell at col, row).             *
 *----------------------------------------------------------------------------*/
static void FillCell(unsigned char *argb, int col, int row, int x, int y, int w, int h, int colour)
{
   const unsigned char *rgb = colour_rgb[colour];
   unsigned char *p;
   int i, j;

   for (j = 0; j < h; j++)
   {
      p = argb + ((row * TTX_CELL_H + y + j) * TTX_WIDTH + col * TTX_CELL_W + x) * 4;

      for (i = 0; i < w; i++, p += 4)
      {
         p[0] = 0xFF;
         p[1] = rgb[0];
         p[2] = rgb[1];
         p[3] = rgb[2];
      }
   }
}
/*=*/

/*=----------------------------- DrawGlyph() ---------------------------------*
 * Draws Latin-1 character 'c', blending the anti-aliased glyph from bg to fg *
 *----------------------------------------------------------------------------*/
static void DrawGlyph(unsigned char *argb, int col, int row, unsigned int c, struct Style st)
{
   const unsigned char *fg = colour_rgb[st.fg], *bg = colour_rgb[st.bg];
   const unsigned char (*glyph)[TTXFONT_BPR];
   unsigned char *p;
   int x, y, a, k;

   if (c >= 0x20 && c <= 0x7E)
      glyph = ttxfont[c - 0x20];
   else if (c >= 0xA0 && c <= 0xFF)
      glyph = ttxfont[c - 0xA0 + 95];
   else
      glyph = ttxfont['?' - 0x20];

   for (y = 0; y < TTX_CELL_H; y++)
   {
      p = argb + ((row * TTX_CELL_H + y) * TTX_WIDTH + col * TTX_CELL_W) * 4;

      for (x = 0; x < TTX_CELL_W; x++, p += 4)
      {
         a = (x & 1) ? (glyph[y][x >> 1] & 0x0F) : (glyph[y][x >> 1] >> 4);

         p[0] = 0xFF;
         for (k = 0; k < 3; k++)
            p[k + 1] = bg[k] + ((fg[k] - bg[k]) * a) / 15;
      }
   }
}
/*=*/

/*=----------------------------- DrawMosaic() --------------------------------*
 * Draws a 2x3 block graphics character. 'bits' is the Teletext code          *
 * (0x20-0x3F, 0x60-0x7F): bits 0x01, 0x02 top, 0x04, 0x08 middle and 0x10,   *
 * 0x40 bottom, left and right.                                               *
 *----------------------------------------------------------------------------*/
static void DrawMosaic(unsigned char *argb, int col, int row, unsigned int bits, struct Style st)
{
   static const int xs[3] = { 0, 7, TTX_CELL_W };
   static const int ys[4] = { 0, 5, 11, TTX_CELL_H };
   static const unsigned char mask[6] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x40 };
   int i;

   FillCell(argb, col, row, 0, 0, TTX_CELL_W, TTX_CELL_H, st.bg);

   for (i = 0; i < 6; i++)
   {
      if (bits & mask[i])
         FillCell(argb, col, row, xs[i & 1], ys[i >> 1], xs[(i & 1) + 1] - xs[i & 1], ys[(i >> 1) + 1] - ys[i >> 1], st.fg);
   }
}
/*=*/

/*=----------------------------- MapChar() -----------------------------------*
 * Turns a Unicode character into one the font has (Latin-1).                 *
 *----------------------------------------------------------------------------*/
static unsigned int MapChar(unsigned int cp)
{
   switch (cp)
   {
      case 0x2018: case 0x2019: case 0x201A: case 0x2032: cp = '\''; break;
      case 0x201C: case 0x201D: case 0x201E: case 0x2033: cp = '"';  break;
      case 0x2010: case 0x2011: case 0x2012:
      case 0x2013: case 0x2014: case 0x2015: case 0x2212: cp = '-';  break;
      case 0x2022: case 0x2219: case 0x22C5:              cp = 0xB7; break;
      case 0x2026:                                        cp = '.';  break;
      case 0x20AC:                                        cp = 'E';  break;
      default:
         if (cp < 0x20 || (cp > 0x7E && cp < 0xA0) || cp > 0xFF)
            cp = (cp >= 0xE000 && cp <= 0xF8FF) ? ' ' : '?';   // Unknown graphics: blank
         break;
   }

   return cp;
}
/*=*/

/*=----------------------------- DrawChar() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void DrawChar(unsigned char *argb, int col, int row, unsigned int cp, struct Style st)
{
   if (cp >= 0xF020 && cp <= 0xF07F)
   {
      cp -= 0xF000;

      if (cp >= 0x40 && cp <= 0x5F)
         DrawGlyph(argb, col, row, cp, st);   // Capital letters show through in graphics mode
      else
         DrawMosaic(argb, col, row, cp, st);
      return;
   }

   DrawGlyph(argb, col, row, MapChar(cp), st);
}
/*=*/

/*=----------------------------- DecodeEntity() ------------------------------*
 * 'p' points at '&'. Returns the code point and moves *pp past the ';', or   *
 * returns '&' and moves past it only if it isn't a known entity.             *
 *----------------------------------------------------------------------------*/
static unsigned int DecodeEntity(const char **pp, const char *end)
{
   const char *p = *pp + 1, *semi;
   char name[12];
   int lo, hi, mid, cmp;
   size_t n;
   unsigned long cp;

   for (semi = p; semi < end && semi - p < 10 && *semi != ';'; semi++);

   if (semi >= end || *semi != ';' || semi == p)
   {
      *pp += 1;
      return '&';
   }

   n = semi - p;

   if (*p == '#')
   {
      if (n > 1 && (p[1] == 'x' || p[1] == 'X'))
         cp = strtoul(p + 2, NULL, 16);
      else
         cp = strtoul(p + 1, NULL, 10);

      *pp = semi + 1;
      return cp ? (unsigned int)cp : '?';
   }

   memcpy(name, p, n);
   name[n] = '\0';

   lo = 0;
   hi = sizeof(entities) / sizeof(entities[0]) - 1;

   while (lo <= hi)
   {
      mid = (lo + hi) / 2;
      cmp = strcmp(name, entities[mid].name);

      if (cmp == 0)
      {
         *pp = semi + 1;
         return entities[mid].cp;
      }
      if (cmp < 0) hi = mid - 1; else lo = mid + 1;
   }

   *pp += 1;
   return '&';
}
/*=*/

/*=----------------------------- DecodeUTF8() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static unsigned int DecodeUTF8(const char **pp, const char *end)
{
   const unsigned char *p = (const unsigned char *)*pp;
   unsigned int cp;
   int n, i;

   if      (p[0] < 0x80)           { *pp += 1; return p[0]; }
   else if ((p[0] & 0xE0) == 0xC0) { cp = p[0] & 0x1F; n = 1; }
   else if ((p[0] & 0xF0) == 0xE0) { cp = p[0] & 0x0F; n = 2; }
   else if ((p[0] & 0xF8) == 0xF0) { cp = p[0] & 0x07; n = 3; }
   else                             { *pp += 1; return '?'; }

   for (i = 1; i <= n; i++)
   {
      if ((const char *)p + i >= end || (p[i] & 0xC0) != 0x80)
      {
         *pp += i;
         return '?';
      }
      cp = (cp << 6) | (p[i] & 0x3F);
   }

   *pp += n + 1;
   return cp;
}
/*=*/

/*=----------------------------- GetAttr() -----------------------------------*
 * Finds attribute 'attr' (e.g. "class=\"") in the tag tag..tagend. Returns   *
 * its value and length in *len, or NULL.                                     *
 *----------------------------------------------------------------------------*/
static const char *GetAttr(const char *tag, const char *tagend, const char *attr, size_t *len)
{
   size_t alen = strlen(attr);
   const char *p, *q;

   for (p = tag; p + alen <= tagend; p++)
   {
      if (memcmp(p, attr, alen) == 0)
      {
         p += alen;
         for (q = p; q < tagend && *q != '"'; q++);
         *len = q - p;
         return p;
      }
   }
   return NULL;
}
/*=*/

/*=----------------------------- ApplyClasses() ------------------------------*
 * Applies CSS classes such as "yellow bg-blue" to the style.                 *
 *----------------------------------------------------------------------------*/
static void ApplyClasses(const char *cls, size_t len, struct Style *st)
{
   const char *end = cls + len, *w;
   size_t n;
   int bg, i;

   while (cls < end)
   {
      while (cls < end && *cls == ' ') cls++;
      for (w = cls; w < end && *w != ' '; w++);

      n  = w - cls;
      bg = (n > 3 && memcmp(cls, "bg-", 3) == 0);

      if (bg)
      {
         cls += 3;
         n   -= 3;
      }

      for (i = 0; i < 8; i++)
      {
         if (strlen(colour_names[i]) == n && memcmp(cls, colour_names[i], n) == 0)
         {
            if (bg) st->bg = i; else st->fg = i;
            break;
         }
      }
      cls = w;
   }
}
/*=*/

/*=----------------------------- ttx_render_html() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void ttx_render_html(const char *html, size_t len, unsigned char *argb, ttx_linkfn linkfn, void *userdata)
{
   struct Style stack[STACK_MAX], cur = { COL_WHITE, COL_BLACK };
   const char *p = html, *end = html + len, *gt, *val;
   int row = 0, col = 0, depth = 0;
   int lpage = -1, lrow = 0, lcol = 0;
   unsigned int cp;
   size_t vlen;
   int closing, isa, i;

   for (row = 0; row < TTX_ROWS; row++)
      for (i = 0; i < TTX_COLS; i++)
         FillCell(argb, i, row, 0, 0, TTX_CELL_W, TTX_CELL_H, COL_BLACK);
   row = 0;

   while (p < end && *p)
   {
      if (*p == '<')
      {
         if (!(gt = memchr(p, '>', end - p)))
            break;

         closing = (p[1] == '/');
         val     = p + 1 + closing;
         isa     = (val[0] == 'a' && (val[1] == ' ' || val[1] == '>'));

         if (isa || strncmp(val, "span", 4) == 0)
         {
            if (closing)
            {
               if (isa && lpage >= 0)
               {
                  if (linkfn && row == lrow && col > lcol)
                     linkfn(userdata, lcol * TTX_CELL_W, lrow * TTX_CELL_H, col * TTX_CELL_W - 1, lrow * TTX_CELL_H + TTX_CELL_H - 1, lpage);
                  lpage = -1;
               }

               if (depth > 0 && --depth < STACK_MAX)
                  cur = stack[depth];
            }
            else
            {
               if (depth < STACK_MAX)
                  stack[depth] = cur;
               depth++;

               if ((val = GetAttr(p, gt, "class=\"", &vlen)))
                  ApplyClasses(val, vlen, &cur);

               if (isa && (val = GetAttr(p, gt, "href=\"#", &vlen)))
               {
                  lpage = atoi(val);
                  lrow  = row;
                  lcol  = col;
               }
            }
         }

         p = gt + 1;
         continue;
      }

      cp = (*p == '&') ? DecodeEntity(&p, end) : DecodeUTF8(&p, end);

      if (cp == '\n')
      {
         row++;
         col = 0;
         lrow = row;
         lcol = 0;
         continue;
      }

      if (cp == '\r')
         continue;

      if (row < TTX_ROWS && col < TTX_COLS)
         DrawChar(argb, col, row, cp, cur);

      col++;
   }
}
/*=*/

/*=----------------------------- ttx_json_unescape() -------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
size_t ttx_json_unescape(const char *src, size_t len, char *dst)
{
   const char *end = src + len;
   char *d = dst, hex[5];
   unsigned int cp;

   while (src < end)
   {
      if (*src != '\\' || src + 1 >= end)
      {
         *d++ = *src++;
         continue;
      }

      src++;

      switch (*src++)
      {
         case 'n': *d++ = '\n'; break;
         case 't': *d++ = '\t'; break;
         case 'r': *d++ = '\r'; break;
         case 'b': *d++ = '\b'; break;
         case 'f': *d++ = '\f'; break;
         case 'u':
            if (src + 4 > end)
            {
               src = end;
               break;
            }
            memcpy(hex, src, 4);
            hex[4] = '\0';
            cp = (unsigned int)strtoul(hex, NULL, 16);
            src += 4;

            if (cp >= 0xD800 && cp <= 0xDFFF)   // Surrogates: outside what a page can show
               cp = '?';

            if (cp < 0x80)
               *d++ = cp ? cp : '?';
            else if (cp < 0x800)
            {
               *d++ = 0xC0 | (cp >> 6);
               *d++ = 0x80 | (cp & 0x3F);
            }
            else
            {
               *d++ = 0xE0 | (cp >> 12);
               *d++ = 0x80 | ((cp >> 6) & 0x3F);
               *d++ = 0x80 | (cp & 0x3F);
            }
            break;
         default:   // \" \\ \/ and anything unknown
            *d++ = src[-1];
            break;
      }
   }

   *d = '\0';
   return d - dst;
}
/*=*/

/*=----------------------------- RenderCell() --------------------------------*
 * Draws one cell of a ttx_page into 'px', TTX_CELL_W x TTX_CELL_H ARGB.      *
 *----------------------------------------------------------------------------*/
static void RenderCell(unsigned char px[TTX_CELL_H][TTX_CELL_W][4], const struct ttx_cell *c)
{
   static const int xs[3] = { 0, 7, TTX_CELL_W };
   static const int ys[4] = { 0, 5, 11, TTX_CELL_H };
   static const unsigned char mask[6] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x40 };
   const unsigned char *fg = colour_rgb[c->fg & 7], *bg = colour_rgb[c->bg & 7];
   const unsigned char (*glyph)[TTXFONT_BPR];
   unsigned int cp = c->cp;
   int x, y, a, k, i, gap;

   for (y = 0; y < TTX_CELL_H; y++)
      for (x = 0; x < TTX_CELL_W; x++)
      {
         px[y][x][0] = 0xFF;
         px[y][x][1] = bg[0];
         px[y][x][2] = bg[1];
         px[y][x][3] = bg[2];
      }

   if (c->flags & TTX_CONCEAL)
      return;

   if ((c->flags & TTX_MOSAIC) && !(cp >= 0x40 && cp <= 0x5F))
   {
      // Separated blocks leave a line of background around each block
      gap = (c->flags & TTX_SEPARATED) ? 1 : 0;

      for (i = 0; i < 6; i++)
      {
         if (!(cp & mask[i]))
            continue;

         for (y = ys[i >> 1] + gap; y < ys[(i >> 1) + 1] - gap; y++)
            for (x = xs[i & 1] + gap; x < xs[(i & 1) + 1] - gap; x++)
            {
               px[y][x][1] = fg[0];
               px[y][x][2] = fg[1];
               px[y][x][3] = fg[2];
            }
      }
      return;
   }

   // Text (capital letters also show through in graphics mode)
   cp = (c->flags & TTX_MOSAIC) ? cp : MapChar(cp);

   if (cp >= 0x20 && cp <= 0x7E)
      glyph = ttxfont[cp - 0x20];
   else if (cp >= 0xA0 && cp <= 0xFF)
      glyph = ttxfont[cp - 0xA0 + 95];
   else
      glyph = ttxfont['?' - 0x20];

   for (y = 0; y < TTX_CELL_H; y++)
      for (x = 0; x < TTX_CELL_W; x++)
      {
         a = (x & 1) ? (glyph[y][x >> 1] & 0x0F) : (glyph[y][x >> 1] >> 4);

         for (k = 0; k < 3; k++)
            px[y][x][k + 1] = bg[k] + ((fg[k] - bg[k]) * a) / 15;
      }
}
/*=*/

/*=----------------------------- BlitCell() ----------------------------------*
 * Copies a rendered cell to column col, row row of 'argb', enlarged sw x sh  *
 * times (1 or 2), clipped to the page.                                       *
 *----------------------------------------------------------------------------*/
static void BlitCell(unsigned char *argb, unsigned char px[TTX_CELL_H][TTX_CELL_W][4], int col, int row, int sw, int sh)
{
   int x, y, dx, dy;
   unsigned char *p;

   for (y = 0; y < TTX_CELL_H * sh; y++)
   {
      dy = row * TTX_CELL_H + y;

      if (dy >= TTX_HEIGHT)
         break;

      for (x = 0; x < TTX_CELL_W * sw; x++)
      {
         dx = col * TTX_CELL_W + x;

         if (dx >= TTX_WIDTH)
            break;

         p = argb + (dy * TTX_WIDTH + dx) * 4;
         memcpy(p, px[y / sh][x / sw], 4);
      }
   }
}
/*=*/

/*=----------------------------- ttx_page_clear() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void ttx_page_clear(struct ttx_page *pg)
{
   int r, c;

   for (r = 0; r < TTX_ROWS; r++)
      for (c = 0; c < TTX_COLS; c++)
      {
         pg->cell[r][c].cp    = ' ';
         pg->cell[r][c].fg    = TTX_WHITE;
         pg->cell[r][c].bg    = TTX_BLACK;
         pg->cell[r][c].flags = 0;
      }
}
/*=*/

/*=----------------------------- ttx_page_draw() -----------------------------*
 * Normal cells first, then the double size ones on top of their neighbours.  *
 * The row below a row with double height is not shown: the cells of the      *
 * upper row continue their background down into it.                          *
 *----------------------------------------------------------------------------*/
void ttx_page_draw(const struct ttx_page *pg, unsigned char *argb)
{
   unsigned char px[TTX_CELL_H][TTX_CELL_W][4];
   struct ttx_cell blank;
   const struct ttx_cell *c;
   int r, col, tall, skip = 0;

   memset(argb, 0, TTX_WIDTH * TTX_HEIGHT * 4);

   for (r = 0; r < TTX_ROWS; r++)
   {
      if (skip)
      {
         skip = 0;   // Drawn as part of the row above
         continue;
      }

      for (tall = 0, col = 0; col < TTX_COLS; col++)
         if (pg->cell[r][col].flags & TTX_DOUBLEH)
            tall = 1;

      for (col = 0; col < TTX_COLS; col++)
      {
         c = &pg->cell[r][col];

         if (c->flags & TTX_COVERED)
            continue;

         // Double size cells get their background here, the rest later
         blank = *c;

         if (c->flags & (TTX_DOUBLEW | TTX_DOUBLEH))
         {
            blank.cp    = ' ';
            blank.flags = 0;
         }

         RenderCell(px, &blank);
         BlitCell(argb, px, col, r, 1, 1);

         if (tall && r + 1 < TTX_ROWS)
         {
            blank.cp    = ' ';
            blank.flags = 0;
            RenderCell(px, &blank);
            BlitCell(argb, px, col, r + 1, 1, 1);
         }
      }

      skip = tall;
   }

   for (r = 0; r < TTX_ROWS; r++)
      for (col = 0; col < TTX_COLS; col++)
      {
         c = &pg->cell[r][col];

         if ((c->flags & (TTX_DOUBLEW | TTX_DOUBLEH)) && !(c->flags & TTX_COVERED))
         {
            RenderCell(px, c);
            BlitCell(argb, px, col, r, (c->flags & TTX_DOUBLEW) ? 2 : 1, (c->flags & TTX_DOUBLEH) ? 2 : 1);
         }
      }
}
/*=*/

/*=----------------------------- ttx_next_char() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
unsigned int ttx_next_char(const char **pp, const char *end)
{
   return (**pp == '&') ? DecodeEntity(pp, end) : DecodeUTF8(pp, end);
}
/*=*/
