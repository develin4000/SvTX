/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_rtvslo.c             =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

RTV SLO Teletekst (teletext.rtvslo.si). Sub-page n of a page is the HTML
page teletext.rtvslo.si/<page>/<n>, with the picture in
<img id="mainDisplay" src="/ttxdata/100_0001.png?..."> (480 x 336), the
links as an image map (href="/102/1") and one <a class="podstranLink ...">
per sub-page. Each sub-page is thus two requests, made when the user asks
for it. A page that doesn't exist has no picture.
*/

#include "main.h"

#define SLO_HOST    "https://teletext.rtvslo.si"
#define SLO_WIDTH   480
#define SLO_HEIGHT  336
#define SLO_MAXSUB  50

/* "Sport": S-caron (as in the Slovenian spelling) isn't in Latin-1 */
static const struct IndexEntry slo_index[] =
{
   { "100 - Naslovnica",   100 },
   { "110 - Slovenija",    110 },
   { "140 - Svet",         140 },
   { "160 - Vreme",        160 },
   { "200 - Spored",       200 },
   { "400 - Kultura",      400 },
   { "500 - Sport",        500 },
   { "600 - Zabava",       600 },
   { NULL,                   0 },
};

static BOOL SLO_LoadPage(char *page);
static BOOL SLO_LoadNextSubPage(void);

const struct Provider ProviderRTVSLO =
{
   "RTVSLO",
   "RTV SLO Teletekst",
   SLO_WIDTH, SLO_HEIGHT,
   slo_index,
   SLO_LoadPage,
   SLO_LoadNextSubPage,
   NULL,
   LANG_SL,
};

static char slo_page[4];    // The current page ("100")
static int  slo_total = 0;  // Its number of sub-pages

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_ERROR     2


/*=----------------------------- CountSubPages() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static int CountSubPages(const char *html)
{
   const char *p = html;
   int n = 0;

   while ((p = strstr(p, "class=\"podstranLink")))
   {
      n++;
      p++;
   }

   return n > SLO_MAXSUB ? SLO_MAXSUB : n;
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 * Fetches sub-page 'sub' of slo_page and adds it. On the first sub-page it   *
 * also sets slo_total.                                                       *
 *----------------------------------------------------------------------------*/
static int FetchSubPage(int sub)
{
   static const char imgtag[] = "id=\"mainDisplay\"";
   char urlstr[200];
   const char *img, *tagend, *src;
   UBYTE *html, *png;
   ULONG htmllen, pnglen, srclen;
   struct SubPage *sp;
   int result = FETCH_NOTFOUND;

   sprintf(urlstr, SLO_HOST "/%s/%d", slo_page, sub);

   if (!(html = DownloadData(urlstr, &htmllen)))
      return FETCH_ERROR;

   if ((img = strstr((char *)html, imgtag)) && (tagend = strchr(img, '>')))
   {
      // The <img> tag may have src= before or after the id
      while (img > (char *)html && *img != '<')
         img--;

      if ((src = HtmlAttr(img, tagend, "src=\"", &srclen)) && srclen > 0 && *src == '/' && srclen < sizeof(urlstr) - sizeof(SLO_HOST))
      {
         strcpy(urlstr, SLO_HOST);
         strncat(urlstr, src, srclen);

         result = FETCH_ERROR;

         if ((png = DownloadImage(urlstr, &pnglen)) && (sp = AddSubPage(SUBPAGE_IMAGE, png, pnglen)))
         {
            ParseImageMap(sp, (char *)html, NULL, "/");

            if (sub == 1)
               slo_total = CountSubPages((char *)html);

            result = FETCH_OK;
         }
      }
   }

   FreeVec(html);
   return result;
}
/*=*/

/*=----------------------------- SLO_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL SLO_LoadPage(char *page)
{
   int result;

   slo_total = 0;

   if (strlen(page) != 3)
      return TRUE;   // No such page

   strcpy(slo_page, page);
   result = FetchSubPage(1);

   if (result == FETCH_ERROR)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   if (result == FETCH_OK)
   {
      SetSubPageTotal(slo_total);
      SetMoreSubPages(slo_total > GetSubPageCount());
   }

   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- SLO_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL SLO_LoadNextSubPage(void)
{
   int sub = GetSubPageCount() + 1;

   if (sub > slo_total)
      return FALSE;

   if (FetchSubPage(sub) != FETCH_OK)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   SetMoreSubPages(slo_total > GetSubPageCount());
   return TRUE;
}
/*=*/
