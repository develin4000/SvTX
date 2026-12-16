/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : provider_ard.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

ARD Text (www.ard-text.de). Sub-page n of a page is the HTML page
index.php?page=<page>&sub=<n>, with "1/2" in its sub-page counter. The
Teletext page is a list of rows

   <div><span class='fgw bgb' style='width:0px;'><nobr></nobr></span>
        <span class='fgc bgb' style='width:80px;'><nobr>&nbsp;<a ...
          href='/index.php?page=301'>301</a></nobr></span> ... </div>

for rows 1-23, columns 1-39 (column 0 holds the colour codes, and row 0,
the header, isn't sent). Colours are fgX/bgX with X one of b(lack), r, g,
y, bl(ue), m, c, w; block graphics are pictures named after their colour
and code: <img src='./img/g1w7c.gif'> is a white 0x7C. SvTX draws the page
itself. A page that doesn't exist comes back empty.
*/

#include "main.h"
#include "ttxdraw.h"

#define ARD_URL     "https://www.ard-text.de/index.php?page=%s&sub=%d"
#define ARD_MAXSUB  50

/* u-umlaut and o-umlaut as octal escapes, so that this file stays ASCII */
static const struct IndexEntry ard_index[] =
{
   { "100 - \334bersicht",      100 },
   { "101 - Tagesschau",        101 },
   { "135 - Aus aller Welt",    135 },
   { "155 - Wirtschaft",        155 },
   { "200 - Sport",             200 },
   { "300 - Programm",          300 },
   { "400 - Kultur",            400 },
   { "700 - B\366rse",          700 },
   { "790 - Inhalt A-Z",        790 },
   { NULL,                        0 },
};

static BOOL ARD_LoadPage(char *page);
static BOOL ARD_LoadNextSubPage(void);

const struct Provider ProviderARD =
{
   "ARD",
   "ARD Text",
   TTX_WIDTH, TTX_HEIGHT,
   ard_index,
   ARD_LoadPage,
   ARD_LoadNextSubPage,
   NULL,
   LANG_DE,
};

static char ard_page[4];    // The current page ("100")
static int  ard_total = 0;  // Its number of sub-pages

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_ERROR     2


/*=----------------------------- ArdColour() ---------------------------------*
 * Colour of an ARD colour name ("b", "bl", "w"...), 'len' characters, or -1. *
 *----------------------------------------------------------------------------*/
static int ArdColour(const char *s, int len)
{
   if (len == 2 && s[0] == 'b' && s[1] == 'l')
      return TTX_BLUE;

   if (len != 1)
      return -1;

   switch (s[0])
   {
      case 'b': return TTX_BLACK;
      case 'r': return TTX_RED;
      case 'g': return TTX_GREEN;
      case 'y': return TTX_YELLOW;
      case 'm': return TTX_MAGENTA;
      case 'c': return TTX_CYAN;
      case 'w': return TTX_WHITE;
   }
   return -1;
}
/*=*/

/*=----------------------------- ApplyClasses() ------------------------------*
 * Applies class names such as "fgw bgbl" to fg and bg.                       *
 *----------------------------------------------------------------------------*/
static void ApplyClasses(const char *cls, const char *end, UBYTE *fg, UBYTE *bg)
{
   const char *w;
   int col;

   while (cls < end)
   {
      while (cls < end && *cls == ' ') cls++;
      for (w = cls; w < end && *w != ' '; w++);

      if (w - cls > 2 && (cls[0] == 'f' || cls[0] == 'b') && cls[1] == 'g' && (col = ArdColour(cls + 2, w - cls - 2)) >= 0)
      {
         if (cls[0] == 'f') *fg = col; else *bg = col;
      }
      cls = w;
   }
}
/*=*/

/*=----------------------------- ParseRow() ----------------------------------*
 * Fills row 'row' of 'pg' from the row's HTML (row..end) and adds its links. *
 *----------------------------------------------------------------------------*/
static void ParseRow(struct ttx_page *pg, int row, const char *p, const char *end, struct SubPage *sp)
{
   UBYTE fg = TTX_WHITE, bg = TTX_BLACK, sfg = TTX_WHITE;
   int col = 1, lcol = -1, lpage = 0;
   const char *gt, *val, *name;
   ULONG vlen;
   struct ttx_cell *c;
   unsigned int cp;

   while (p < end)
   {
      if (*p == '<')
      {
         if (!(gt = memchr(p, '>', end - p)))
            break;

         if (strncmp(p, "<span ", 6) == 0)
         {
            if ((val = HtmlAttr(p, gt, "class='", &vlen)))
               ApplyClasses(val, val + vlen, &fg, &bg);
            sfg = fg;
         }
         else if (strncmp(p, "<a ", 3) == 0)
         {
            if ((val = HtmlAttr(p, gt, "class='", &vlen)))
               ApplyClasses(val, val + vlen, &fg, &bg);

            if ((val = HtmlAttr(p, gt, "href='/index.php?page=", &vlen)))
            {
               lpage = atoi(val);
               lcol  = col;
            }
         }
         else if (strncmp(p, "</a>", 4) == 0)
         {
            if (lcol >= 0 && col > lcol && lpage >= 100 && lpage <= 899)
               AddSubPageLink(sp, lcol * TTX_CELL_W, row * TTX_CELL_H, col * TTX_CELL_W - 1, row * TTX_CELL_H + TTX_CELL_H - 1, lpage);
            lcol = -1;
            fg   = sfg;   // The link's own colour ends with it
         }
         else if (strncmp(p, "<img ", 5) == 0)
         {
            // Block graphics: ./img/g1<colour><code>.gif
            if ((val = HtmlAttr(p, gt, "src='", &vlen)) && (name = strstr(val, "img/g1")) && name < val + vlen)
            {
               const char *dot = memchr(name, '.', val + vlen - name);
               int ccol;

               name += 6;

               if (dot && dot - name >= 3 && (ccol = ArdColour(name, dot - name - 2)) >= 0 && col < TTX_COLS)
               {
                  c = &pg->cell[row][col++];
                  c->cp    = strtoul(dot - 2, NULL, 16) & 0x7F;
                  c->fg    = ccol;
                  c->bg    = bg;
                  c->flags = TTX_MOSAIC;
               }
            }
         }

         p = gt + 1;
         continue;
      }

      cp = ttx_next_char(&p, end);

      if (cp == '\n' || cp == '\r' || cp == '\t')
         continue;

      if (cp == 0xA0)
         cp = ' ';

      if (col < TTX_COLS)
      {
         c = &pg->cell[row][col++];
         c->cp = cp;
         c->fg = fg;
         c->bg = bg;
      }
   }
}
/*=*/

/*=----------------------------- ParsePage() ---------------------------------*
 * Draws the Teletext page in 'html' as sub-page 'sub' and adds it. Returns   *
 * FETCH_NOTFOUND if it has no page in it.                                    *
 *----------------------------------------------------------------------------*/
static int ParsePage(const char *html, int sub)
{
   static const char rowtag[] = "<div><span class='";
   const char *p, *next, *stop, *counter;
   struct ttx_page *pg;
   struct SubPage *sp;
   UBYTE *pixels;
   char head[48];
   int row, i, n, total;

   if (!(p = strstr(html, "id='ardtext_classic'")) && !(p = strstr(html, "id=\"ardtext_classic\"")))
      return FETCH_NOTFOUND;

   if (!(p = strstr(p, rowtag)))
      return FETCH_NOTFOUND;

   if (!(pg = AllocVec(sizeof(struct ttx_page), MEMF_ANY)))
      return FETCH_ERROR;

   if (!(pixels = AllocVec(TTX_WIDTH * TTX_HEIGHT * 4, MEMF_ANY)))
   {
      FreeVec(pg);
      return FETCH_ERROR;
   }

   // The page store owns the pixels from here on, also on failure
   if (!(sp = AddSubPage(SUBPAGE_ARGB, pixels, TTX_WIDTH * TTX_HEIGHT * 4)))
   {
      FreeVec(pg);
      return FETCH_ERROR;
   }

   ttx_page_clear(pg);

   // Row 0 isn't sent: a header of our own
   n = sprintf(head, " %s.%d  ARD Text", ard_page, sub);
   for (i = 0; i < n && i < TTX_COLS; i++)
   {
      pg->cell[0][i].cp = head[i];
      pg->cell[0][i].fg = (i < 7) ? TTX_WHITE : TTX_YELLOW;
   }

   // The rows end where the block after them starts
   if (!(stop = strstr(p, "id=\"ctc_test\"")))
      stop = p + strlen(p);

   for (row = 1; p && p < stop && row < TTX_ROWS; row++, p = next)
   {
      if (!(next = strstr(p + 1, rowtag)) || next > stop)
         next = NULL;

      ParseRow(pg, row, p, next ? next : stop, sp);
   }

   ttx_page_draw(pg, sp->data);
   FreeVec(pg);

   if (sub == 1)
   {
      // "1/2": number of sub-pages
      ard_total = 1;

      if ((counter = strstr(html, "subpageCounter")) && (counter = strchr(counter, '>')))
      {
         while (*++counter == ' ');

         if (sscanf(counter, "%*d/%d", &total) == 1 && total > 1)
            ard_total = total > ARD_MAXSUB ? ARD_MAXSUB : total;
      }
   }

   return FETCH_OK;
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static int FetchSubPage(int sub)
{
   char urlstr[100];
   UBYTE *html;
   ULONG len;
   int result;

   sprintf(urlstr, ARD_URL, ard_page, sub);

   // A missing page comes back empty, which looks the same as a failed download
   if (!(html = DownloadData(urlstr, &len)))
      return FETCH_NOTFOUND;

   result = ParsePage((char *)html, sub);
   FreeVec(html);
   return result;
}
/*=*/

/*=----------------------------- ARD_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL ARD_LoadPage(char *page)
{
   int result;

   ard_total = 0;

   if (strlen(page) != 3)
      return TRUE;   // No such page

   strcpy(ard_page, page);
   result = FetchSubPage(1);

   if (result == FETCH_ERROR)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   if (result == FETCH_OK)
   {
      SetSubPageTotal(ard_total);
      SetMoreSubPages(ard_total > GetSubPageCount());
   }

   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- ARD_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL ARD_LoadNextSubPage(void)
{
   int sub = GetSubPageCount() + 1;

   if (sub > ard_total)
      return FALSE;

   if (FetchSubPage(sub) != FETCH_OK)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   SetMoreSubPages(ard_total > GetSubPageCount());
   return TRUE;
}
/*=*/
