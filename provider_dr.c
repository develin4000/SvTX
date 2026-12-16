/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : provider_dr.c                 =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

DR Tekst-TV (dr.dk). Sub-page n of a page is the HTML page
www.dr.dk/cgi-bin/fttv1.exe/<page>/<n>, with the picture in
<IMG ... SRC="/fttvimg/DR1/100_0001-199.gif"> (320 x 375; the number at the
end changes all the time), the links in <map name="ttv"> (href=
"/cgi-bin/fttv1.exe/105") and, in a second map, a link to the next sub-page
(".../100/2") if there is one. The last sub-page links back to the first.
Sub-pages are fetched when the user asks for them. A page that doesn't
exist has no picture.
*/

#include "main.h"

#define DR_HOST     "https://www.dr.dk"
#define DR_PAGEURL  DR_HOST "/cgi-bin/fttv1.exe/"
#define DR_WIDTH    320
#define DR_HEIGHT   375
#define DR_MAXSUB   50

static const struct IndexEntry dr_index[] =
{
   { "100 - Forside",      100 },
   { "106 - Indhold",      106 },
   { "110 - Nyheder",      110 },
   { "200 - Sport",        200 },
   { "265 - Spil",         265 },
   { "300 - TV",           300 },
   { "480 - Lufthavne",    480 },
   { "600 - Radio",        600 },
   { NULL,                   0 },
};

static BOOL DR_LoadPage(char *page);
static BOOL DR_LoadNextSubPage(void);

const struct Provider ProviderDR =
{
   "DR",
   "DR Tekst-TV",
   DR_WIDTH, DR_HEIGHT,
   dr_index,
   DR_LoadPage,
   DR_LoadNextSubPage,
   NULL,
   LANG_DA,
};

static char dr_page[4];    // The current page ("100")
static BOOL dr_more;       // It has a sub-page after the last one loaded

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_ERROR     2


/*=----------------------------- FetchOnce() ---------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static int FetchOnce(int sub)
{
   static const char imgtag[] = "SRC=\"/fttvimg/";
   char urlstr[200], nextlink[48];
   const char *img, *end, *map, *mapend;
   UBYTE *html, *gif;
   ULONG htmllen, giflen;
   struct SubPage *sp;
   int result = FETCH_NOTFOUND;

   sprintf(urlstr, DR_PAGEURL "%s/%d", dr_page, sub);

   if (!(html = DownloadData(urlstr, &htmllen)))
      return FETCH_ERROR;

   // A missing page (or sub-page) says "Denne side er desvaerre ikke tilgaengelig" and has no picture
   if ((img = strstr((char *)html, imgtag)))
   {
      img += 5;   // Past SRC="

      if ((end = strchr(img, '"')) && end - img < (int)(sizeof(urlstr) - sizeof(DR_HOST)))
      {
         strcpy(urlstr, DR_HOST);
         strncat(urlstr, img, end - img);

         result = FETCH_ERROR;

         if ((gif = DownloadImage(urlstr, &giflen)) && (sp = AddSubPage(SUBPAGE_IMAGE, gif, giflen)))
         {
            // Only the page's own map; the second one holds the navigation buttons
            if ((map = strstr((char *)html, "name=\"ttv\"")) && (mapend = strstr(map, "</map>")))
               ParseImageMap(sp, map, mapend, "/cgi-bin/fttv1.exe/");

            sprintf(nextlink, "fttv1.exe/%s/%d\"", dr_page, sub + 1);
            dr_more = (strstr((char *)html, nextlink) != NULL) && GetSubPageCount() < DR_MAXSUB;

            result = FETCH_OK;
         }
      }
   }

   FreeVec(html);
   return result;
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 * Fetches sub-page 'sub' of dr_page, adds it and updates dr_more. DR renames *
 * its pictures all the time, so a picture that has just gone gets a second   *
 * try with a fresh page.                                                     *
 *----------------------------------------------------------------------------*/
static int FetchSubPage(int sub)
{
   int result = FetchOnce(sub);

   if (result == FETCH_ERROR)
      result = FetchOnce(sub);

   return result;
}
/*=*/

/*=----------------------------- DR_LoadPage() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL DR_LoadPage(char *page)
{
   int result;

   dr_more = FALSE;

   if (strlen(page) != 3)
      return TRUE;   // No such page

   strcpy(dr_page, page);
   result = FetchSubPage(1);

   if (result == FETCH_ERROR)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   SetMoreSubPages(dr_more);
   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- DR_LoadNextSubPage() ------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL DR_LoadNextSubPage(void)
{
   if (!dr_more)
      return FALSE;

   if (FetchSubPage(GetSubPageCount() + 1) != FETCH_OK)
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));   // dr_more stays, so it can be tried again
      return FALSE;
   }

   SetMoreSubPages(dr_more);
   return TRUE;
}
/*=*/
