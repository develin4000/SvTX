/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_ruv.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

RUV Textavarp (textavarp.is). Sub-page n of a page is the HTML page
/sida/<page>/<n>. Inside <div id="layerData"> are rows 1-23 of the page,
40 characters each:

   <div><pre><span style='color:blue'> <span style='background-color:blue'>
        <span style='color:white'> Allt um ... <a href='/sida/160/1'>160</a>
        </pre></div>

The spans aren't closed; each one changes the colour from there on. Block
graphics are the private-use characters U+EE00-U+EE5F, U+EE00 + n being
the G1 code n + 0x20 (so U+EE5F is the full block 0x7F). SvTX draws the
page itself. A page or sub-page that doesn't exist comes back with empty
rows, and nothing tells how many sub-pages a page has, so the next one is
fetched ahead to know whether there is one.
*/

#include "main.h"
#include "ttxdraw.h"

#define RUV_URL     "https://textavarp.is/sida/%s/%d"
#define RUV_MAXSUB  50

/* Icelandic letters as Latin-1 octal escapes, so that this file stays ASCII:
   \341 a-acute, \351 e-acute, \355 i-acute, \363 o-acute, \366 o-umlaut,
   \360 eth, \376 thorn, \315 I-acute, \332 U-acute */
static const struct IndexEntry ruv_index[] =
{
   { "100 - Fors\355\360a",           100 },
   { "101 - Fr\351ttir",              101 },
   { "102 - Innlendar",               102 },
   { "103 - Erlendar",                103 },
   { "140 - Landsbygg\360in",         140 },
   { "169 - Weather forecast",        169 },
   { "200 - Dagskr\341",              200 },
   { "300 - \315\376r\363ttir",       300 },
   { "400 - Samg\366ngur",            400 },
   { "555 - Efnisyfirlit",            555 },
   { NULL,                              0 },
};

static BOOL RUV_LoadPage(char *page);
static BOOL RUV_LoadNextSubPage(void);
static void RUV_FreePage(void);

const struct Provider ProviderRUV =
{
   "RUV",
   "R\332V Textavarp",
   TTX_WIDTH, TTX_HEIGHT,
   ruv_index,
   RUV_LoadPage,
   RUV_LoadNextSubPage,
   RUV_FreePage,
   LANG_IS,
};

static char  ruv_page[4];          // The current page ("100")
static int   ruv_sub  = 0;         // The last sub-page added
static UBYTE *ruv_next = NULL;     // HTML of sub-page ruv_sub + 1, if it exists


/*=----------------------------- RUV_FreePage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void RUV_FreePage(void)
{
   if (ruv_next)
      FreeVec(ruv_next);

   ruv_next = NULL;
   ruv_sub  = 0;
}
/*=*/

/*=----------------------------- RuvColour() ---------------------------------*
 * Colour of a CSS colour name, 'len' characters, or -1.                      *
 *----------------------------------------------------------------------------*/
static int RuvColour(const char *s, int len)
{
   static const char *names[] = { "black", "red", "green", "yellow", "blue", "magenta", "cyan", "white" };
   int i;

   for (i = 0; i < 8; i++)
   {
      if ((int)strlen(names[i]) == len && strncmp(s, names[i], len) == 0)
         return i;   // TTX_BLACK..TTX_WHITE are in this order
   }
   return -1;
}
/*=*/

/*=----------------------------- ApplyStyle() --------------------------------*
 * Applies a style such as "color:cyan" or "background-color:blue".           *
 *----------------------------------------------------------------------------*/
static void ApplyStyle(const char *st, const char *end, UBYTE *fg, UBYTE *bg)
{
   const char *colon, *e;
   int col;

   while (st < end)
   {
      for (e = st; e < end && *e != ';'; e++);

      if ((colon = memchr(st, ':', e - st)))
      {
         if ((col = RuvColour(colon + 1, e - colon - 1)) >= 0)
         {
            if (colon - st == 5 && strncmp(st, "color", 5) == 0)
               *fg = col;
            else if (colon - st == 16 && strncmp(st, "background-color", 16) == 0)
               *bg = col;
         }
      }

      for (st = e; st < end && (*st == ';' || *st == ' '); st++);
   }
}
/*=*/

/*=----------------------------- ParseRow() ----------------------------------*
 * Fills row 'row' of 'pg' from the row's HTML (p..end) and adds its links to *
 * 'sp' (if not NULL). Returns TRUE if the row has anything but spaces.       *
 *----------------------------------------------------------------------------*/
static BOOL ParseRow(struct ttx_page *pg, int row, const char *p, const char *end, struct SubPage *sp)
{
   UBYTE fg = TTX_WHITE, bg = TTX_BLACK;
   int col = 0, lcol = -1, lpage = 0;
   const char *gt, *val;
   ULONG vlen;
   struct ttx_cell *c;
   unsigned int cp;
   BOOL content = FALSE;

   while (p < end)
   {
      if (*p == '<')
      {
         if (!(gt = memchr(p, '>', end - p)))
            break;

         if (strncmp(p, "<span ", 6) == 0)
         {
            if ((val = HtmlAttr(p, gt, "style='", &vlen)))
               ApplyStyle(val, val + vlen, &fg, &bg);
         }
         else if (strncmp(p, "<a ", 3) == 0)
         {
            if ((val = HtmlAttr(p, gt, "href='/sida/", &vlen)))
            {
               lpage = atoi(val);
               lcol  = col;
            }
         }
         else if (strncmp(p, "</a>", 4) == 0)
         {
            if (sp && lcol >= 0 && col > lcol && lpage >= 100 && lpage <= 899)
               AddSubPageLink(sp, lcol * TTX_CELL_W, row * TTX_CELL_H, col * TTX_CELL_W - 1, row * TTX_CELL_H + TTX_CELL_H - 1, lpage);
            lcol = -1;
         }

         p = gt + 1;
         continue;
      }

      cp = ttx_next_char(&p, end);

      if (cp == '\n' || cp == '\r' || cp == '\t')
         continue;

      if (cp == 0xA0)
         cp = ' ';

      if (col >= TTX_COLS)
         continue;

      c = &pg->cell[row][col++];
      c->fg = fg;
      c->bg = bg;

      if (cp >= 0xEE00 && cp <= 0xEE5F)
      {
         cp = cp - 0xEE00 + 0x20;

         // 0x40-0x5F are capital letters, also in graphics mode
         if (cp < 0x40 || cp >= 0x60)
         {
            c->cp    = cp;
            c->flags = TTX_MOSAIC;
            content  = TRUE;
            continue;
         }
      }
      else if (cp >= 0xE000 && cp <= 0xF8FF)
         cp = ' ';   // Graphics that aren't known

      c->cp = cp;

      if (cp != ' ')
         content = TRUE;
   }

   return content;
}
/*=*/

/*=----------------------------- FindRows() ----------------------------------*
 * Returns the first row of the page in 'html', or NULL.                      *
 *----------------------------------------------------------------------------*/
static const char *FindRows(const char *html)
{
   const char *p;

   if (!(p = strstr(html, "id=\"layerData\"")))
      return NULL;

   return strstr(p, "<pre>");
}
/*=*/

/*=----------------------------- ParsePage() ---------------------------------*
 * Draws the page in 'html' into 'pg' and adds the links to 'sp' (if not      *
 * NULL). Returns TRUE if the page has anything in it.                        *
 *----------------------------------------------------------------------------*/
static BOOL ParsePage(const char *html, struct ttx_page *pg, struct SubPage *sp)
{
   const char *p, *end;
   int row;
   BOOL content = FALSE;

   ttx_page_clear(pg);

   if (!(p = FindRows(html)))
      return FALSE;

   for (row = 1; row < TTX_ROWS && (p = strstr(p, "<pre>")); row++, p = end)
   {
      p += 5;

      if (!(end = strstr(p, "</pre>")))
         break;

      if (ParseRow(pg, row, p, end, sp))
         content = TRUE;
   }

   return content;
}
/*=*/

/*=----------------------------- HasPage() -----------------------------------*
 * TRUE if 'html' holds a page with something in it.                          *
 *----------------------------------------------------------------------------*/
static BOOL HasPage(const char *html)
{
   struct ttx_page *pg;
   BOOL content;

   if (!(pg = AllocVec(sizeof(struct ttx_page), MEMF_ANY)))
      return FALSE;

   content = ParsePage(html, pg, NULL);
   FreeVec(pg);
   return content;
}
/*=*/

/*=----------------------------- AddPage() -----------------------------------*
 * Draws the page in 'html' as sub-page 'sub' and adds it.                    *
 *----------------------------------------------------------------------------*/
static BOOL AddPage(const char *html, int sub)
{
   struct ttx_page *pg;
   struct SubPage *sp;
   UBYTE *pixels;
   char head[48];
   int i, n;

   if (!(pg = AllocVec(sizeof(struct ttx_page), MEMF_ANY)))
      return FALSE;

   if (!(pixels = AllocVec(TTX_WIDTH * TTX_HEIGHT * 4, MEMF_ANY)))
   {
      FreeVec(pg);
      return FALSE;
   }

   // The page store owns the pixels from here on, also on failure
   if (!(sp = AddSubPage(SUBPAGE_ARGB, pixels, TTX_WIDTH * TTX_HEIGHT * 4)))
   {
      FreeVec(pg);
      return FALSE;
   }

   ParsePage(html, pg, sp);

   // Row 0 isn't sent: a header of our own
   n = sprintf(head, " %s.%d  R\332V Textavarp", ruv_page, sub);
   for (i = 0; i < n && i < TTX_COLS; i++)
   {
      pg->cell[0][i].cp = (UBYTE)head[i];
      pg->cell[0][i].fg = (i < 7) ? TTX_WHITE : TTX_YELLOW;
   }

   ttx_page_draw(pg, sp->data);
   FreeVec(pg);
   return TRUE;
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 * Downloads sub-page 'sub' of the current page. Returns its HTML, or NULL if *
 * the download failed.                                                       *
 *----------------------------------------------------------------------------*/
static UBYTE *FetchSubPage(int sub)
{
   char urlstr[100];
   ULONG len;

   sprintf(urlstr, RUV_URL, ruv_page, sub);
   return DownloadData(urlstr, &len);
}
/*=*/

/*=----------------------------- FetchAhead() --------------------------------*
 * Fetches the sub-page after ruv_sub into ruv_next, if there is one.         *
 *----------------------------------------------------------------------------*/
static void FetchAhead(void)
{
   ruv_next = NULL;

   // A failed download is taken as no more sub-pages
   if (ruv_sub < RUV_MAXSUB && (ruv_next = FetchSubPage(ruv_sub + 1)) && !HasPage((char *)ruv_next))
   {
      FreeVec(ruv_next);
      ruv_next = NULL;
   }

   SetMoreSubPages(ruv_next != NULL);
}
/*=*/

/*=----------------------------- RUV_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL RUV_LoadPage(char *page)
{
   UBYTE *html;

   RUV_FreePage();   // Normally already done by FreeSubPages()

   if (strlen(page) != 3)
      return TRUE;   // No such page

   strcpy(ruv_page, page);

   if (!(html = FetchSubPage(1)))
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   if (!HasPage((char *)html))
   {
      FreeVec(html);
      return TRUE;   // No such page
   }

   if (!AddPage((char *)html, 1))
   {
      FreeVec(html);
      SetGaugeStatus(GetString(STR_ERR_PARSE));
      return FALSE;
   }

   FreeVec(html);
   ruv_sub = 1;
   FetchAhead();
   return TRUE;
}
/*=*/

/*=----------------------------- RUV_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL RUV_LoadNextSubPage(void)
{
   UBYTE *html = ruv_next;

   if (!html)
      return FALSE;

   if (!AddPage((char *)html, ruv_sub + 1))
   {
      SetGaugeStatus(GetString(STR_ERR_PARSE));   // ruv_next is kept, so it can be tried again
      return FALSE;
   }

   FreeVec(html);
   ruv_sub++;
   FetchAhead();
   return TRUE;
}
/*=*/
