/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_hrtext.c             =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

hr-text, the Teletext of Hessischer Rundfunk (www.hr-text.de). Sub-page n
of a page is the HTML page ttxweb/?page=<page>&sub=<n>, with "01 / 02" as
its sub-page counter. The Teletext page is 25 rows of 40 characters,

   <pre class="ttxRow" id="row3"><span class="bg0 fg7">Inhalt A-Z </span>
   <span class="bg0 fg7"><a href="?page=102">102</a></span> ...</pre>

with fgN/bgN as colours (0-7 in the usual Teletext order), block graphics
as <span class="g1c470">&nbsp;</span> (c contiguous or s separated, colour
4, code 0x70), dw/dh/ds for double width/height/size (a double width
character is followed by a covered blank one) and co for concealed text.
SvTX draws the page itself. A page that doesn't exist is sub-page 00.
*/

#include "main.h"
#include "ttxdraw.h"

#define HR_URL      "https://www.hr-text.hr-fernsehen.de/ttxweb/?page=%s&sub=%d"
#define HR_MAXSUB   50
#define HR_DEPTH    16

/* o-umlaut as an octal escape, so that this file stays ASCII */
static const struct IndexEntry hr_index[] =
{
   { "100 - Startseite",            100 },
   { "102 - Inhalt A-Z",            102 },
   { "112 - Nachrichten",           112 },
   { "170 - Wetter",                170 },
   { "200 - Sport",                 200 },
   { "300 - hr-fernsehen",          300 },
   { "400 - H\366rfunk",            400 },
   { "600 - Service",               600 },
   { NULL,                            0 },
};

static BOOL HR_LoadPage(char *page);
static BOOL HR_LoadNextSubPage(void);

const struct Provider ProviderHRText =
{
   "HRTEXT",
   "hr-text",
   TTX_WIDTH, TTX_HEIGHT,
   hr_index,
   HR_LoadPage,
   HR_LoadNextSubPage,
   NULL,
   LANG_DE,
};

static char hr_page[4];    // The current page ("100")
static int  hr_total = 0;  // Its number of sub-pages

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_ERROR     2

/* What a <span> sets */
struct HrStyle
{
   UBYTE fg, bg, flags;
   UBYTE mosaic;       // Block graphics code of a g1 span, or 0
};


/*=----------------------------- ApplyClasses() ------------------------------*
 * Applies class names such as "bg0 fg7 dw" or "g1c470" to the style.         *
 *----------------------------------------------------------------------------*/
static void ApplyClasses(const char *cls, const char *end, struct HrStyle *st)
{
   const char *w;
   int n;

   while (cls < end)
   {
      while (cls < end && *cls == ' ') cls++;
      for (w = cls; w < end && *w != ' '; w++);

      n = w - cls;

      if (n == 3 && (cls[0] == 'f' || cls[0] == 'b') && cls[1] == 'g' && cls[2] >= '0' && cls[2] <= '7')
      {
         if (cls[0] == 'f') st->fg = cls[2] - '0'; else st->bg = cls[2] - '0';
      }
      else if (n == 2 && cls[0] == 'd' && cls[1] == 'w')
         st->flags |= TTX_DOUBLEW;
      else if (n == 2 && cls[0] == 'd' && cls[1] == 'h')
         st->flags |= TTX_DOUBLEH;
      else if (n == 2 && cls[0] == 'd' && cls[1] == 's')
         st->flags |= TTX_DOUBLEW | TTX_DOUBLEH;
      else if (n == 2 && cls[0] == 'c' && cls[1] == 'o')
         st->flags |= TTX_CONCEAL;
      else if (n == 6 && cls[0] == 'g' && cls[1] == '1' && (cls[2] == 'c' || cls[2] == 's') && cls[3] >= '0' && cls[3] <= '7')
      {
         // g1c470: contiguous, colour 4, code 0x70
         char code[3] = { cls[4], cls[5], 0 };

         st->mosaic = strtoul(code, NULL, 16) & 0x7F;
         st->fg     = cls[3] - '0';

         if (cls[2] == 's')
            st->flags |= TTX_SEPARATED;
      }
      cls = w;
   }
}
/*=*/

/*=----------------------------- ParseRow() ----------------------------------*
 * Fills row 'row' of 'pg' from the row's HTML (p..end) and adds its links.   *
 *----------------------------------------------------------------------------*/
static void ParseRow(struct ttx_page *pg, int row, const char *p, const char *end, struct SubPage *sp)
{
   struct HrStyle stack[HR_DEPTH], cur = { TTX_WHITE, TTX_BLACK, 0, 0 };
   int depth = 0, col = 0, lcol = -1, lpage = 0, cover = 0, y2;
   const char *gt, *val;
   ULONG vlen;
   struct ttx_cell *c;
   unsigned int cp;

   while (p < end)
   {
      if (*p == '<')
      {
         if (!(gt = memchr(p, '>', end - p)))
            break;

         if (strncmp(p, "<span", 5) == 0)
         {
            if (depth < HR_DEPTH)
               stack[depth] = cur;
            depth++;

            cur.mosaic = 0;   // Only for this span's own character

            if ((val = HtmlAttr(p, gt, "class=\"", &vlen)))
               ApplyClasses(val, val + vlen, &cur);
         }
         else if (strncmp(p, "</span>", 7) == 0)
         {
            if (depth > 0 && --depth < HR_DEPTH)
               cur = stack[depth];
         }
         else if (strncmp(p, "<a ", 3) == 0)
         {
            if ((val = HtmlAttr(p, gt, "href=\"?page=", &vlen)))
            {
               lpage = atoi(val);
               lcol  = col;
            }
         }
         else if (strncmp(p, "</a>", 4) == 0)
         {
            if (lcol >= 0 && col > lcol && lpage >= 100 && lpage <= 899)
            {
               // A double height link reaches into the row below
               y2 = row * TTX_CELL_H + ((pg->cell[row][lcol].flags & TTX_DOUBLEH) ? 2 : 1) * TTX_CELL_H - 1;
               AddSubPageLink(sp, lcol * TTX_CELL_W, row * TTX_CELL_H, col * TTX_CELL_W - 1, y2, lpage);
            }
            lcol = -1;
         }

         p = gt + 1;
         continue;
      }

      cp = ttx_next_char(&p, end);

      if (cp == '\n' || cp == '\r')
         continue;

      if (col >= TTX_COLS)
         continue;

      c = &pg->cell[row][col++];
      c->fg    = cur.fg;
      c->bg    = cur.bg;
      c->flags = cur.flags;
      c->cp    = (cp == 0xA0) ? ' ' : cp;

      if (cur.mosaic)
      {
         c->cp     = cur.mosaic;
         c->flags |= TTX_MOSAIC;
      }

      // The blank after a double width character is under it
      if (cover)
         c->flags = TTX_COVERED;

      cover = !cover && (c->flags & TTX_DOUBLEW);
   }
}
/*=*/

/*=----------------------------- ParsePage() ---------------------------------*
 * Draws the Teletext page in 'html' as a sub-page and adds it. Returns       *
 * FETCH_NOTFOUND if it isn't the page asked for.                             *
 *----------------------------------------------------------------------------*/
static int ParsePage(const char *html, int sub)
{
   static const char rowtag[] = "<pre class=\"ttxRow\" id=\"row";
   const char *p, *end, *title, *counter;
   struct ttx_page *pg;
   struct SubPage *sp;
   UBYTE *pixels;
   int row, n, total;

   // A missing page is sub-page 00 ("150.00 ... Seite nicht vorhanden"), or page 899.00
   if (!(title = strstr(html, "<title>hr-text Seite ")) || sscanf(title + 21, "%d.%d", &n, &total) != 2 ||
       n != atoi(hr_page) || total == 0)
      return FETCH_NOTFOUND;

   if (!(p = strstr(html, rowtag)))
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

   for (; p; p = strstr(end, rowtag))
   {
      row = atoi(p + sizeof(rowtag) - 1);

      if (!(p = strchr(p, '>')) || !(end = strstr(p, "</pre>")))
         break;

      if (row >= 0 && row < TTX_ROWS)
         ParseRow(pg, row, p + 1, end, sp);
   }

   ttx_page_draw(pg, sp->data);
   FreeVec(pg);

   if (sub == 1)
   {
      // "01 / 02": number of sub-pages
      hr_total = 1;

      if ((counter = strstr(html, "subpagenum\">")) && sscanf(counter + 12, "%d / %d", &n, &total) == 2 && total > 1)
         hr_total = total > HR_MAXSUB ? HR_MAXSUB : total;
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

   sprintf(urlstr, HR_URL, hr_page, sub);

   if (!(html = DownloadData(urlstr, &len)))
      return FETCH_ERROR;

   result = ParsePage((char *)html, sub);
   FreeVec(html);
   return result;
}
/*=*/

/*=----------------------------- HR_LoadPage() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL HR_LoadPage(char *page)
{
   int result;

   hr_total = 0;

   if (strlen(page) != 3)
      return TRUE;   // No such page

   strcpy(hr_page, page);
   result = FetchSubPage(1);

   if (result == FETCH_ERROR)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   if (result == FETCH_OK)
   {
      SetSubPageTotal(hr_total);
      SetMoreSubPages(hr_total > GetSubPageCount());
   }

   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- HR_LoadNextSubPage() ------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL HR_LoadNextSubPage(void)
{
   int sub = GetSubPageCount() + 1;

   if (sub > hr_total)
      return FALSE;

   if (FetchSubPage(sub) != FETCH_OK)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   SetMoreSubPages(hr_total > GetSubPageCount());
   return TRUE;
}
/*=*/
