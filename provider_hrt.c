/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_hrt.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

HRT Teletekst (teletekst.hrt.hr). The API that the site uses,
teletekst.hrt.hr/api/getNewPage?pageNum=<page>-<sub>.HTML (sub "01", "02",
...), returns JSON with the sub-page as a base64 GIF data URI ("ttxImg",
520 x 400), its links ("map": {"areas": [{"name": "110-01.HTML",
"coords": [x1, y1, x2, y2]}]}) and the next sub-page in
documentJson.DOCUMENT.NEXT_SUBPAGEREF._attributes.value ("100-02" or "").
Sub-pages are fetched one at a time. A missing page gives an empty reply.
*/

#include "main.h"

#define HRT_URL     "https://teletekst.hrt.hr/api/getNewPage?pageNum=%s.HTML"
#define HRT_WIDTH   520
#define HRT_HEIGHT  400
#define HRT_MAXSUB  50
#define HRT_IDLEN   8       // "123-45"

static const struct IndexEntry hrt_index[] =
{
   { "100 - Naslovnica",   100 },
   { "110 - Hrvatska",     110 },
   { "150 - Svijet",       150 },
   { "250 - Kultura",      250 },
   { "300 - Program",      300 },
   { "450 - Vrijeme",      450 },
   { "500 - Sport",        500 },
   { NULL,                   0 },
};

static BOOL HRT_LoadPage(char *page);
static BOOL HRT_LoadNextSubPage(void);

const struct Provider ProviderHRT =
{
   "HRT",
   "HRT Teletekst",
   HRT_WIDTH, HRT_HEIGHT,
   hrt_index,
   HRT_LoadPage,
   HRT_LoadNextSubPage,
   NULL,
   LANG_HR,
};

static char hrt_next[HRT_IDLEN];   // Id of the next sub-page ("100-02"), or ""

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_BADDATA   2


/*=----------------------------- ValidId() -----------------------------------*
 * TRUE if 'id' is "ddd-dd" and its sub-page number is above 'cursub'.        *
 *----------------------------------------------------------------------------*/
static BOOL ValidId(const char *id, int len, int cursub)
{
   int i;

   if (len != 6 || id[3] != '-')
      return FALSE;

   for (i = 0; i < 6; i++)
   {
      if (i != 3 && (id[i] < '0' || id[i] > '9'))
         return FALSE;
   }

   return atoi(id + 4) > cursub;   // Never go backwards, so a loop can't happen
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 * Fetches sub-page 'id' ("100-01"), adds it and updates hrt_next.            *
 *----------------------------------------------------------------------------*/
static int FetchSubPage(const char *id)
{
   char urlstr[120];
   UBYTE *rawbuf, *gif;
   ULONG rawlen, gifsize;
   jsmntok_t *t;
   struct SubPage *sp;
   const char *json;
   char *img;
   int r, tok, map, areas, coords, k, n, m, cursub, result = FETCH_BADDATA;
   LONG c[4];

   hrt_next[0] = '\0';
   cursub = atoi(id + 4);

   sprintf(urlstr, HRT_URL, id);

   if (!(rawbuf = DownloadData(urlstr, &rawlen)))
      return FETCH_NOTFOUND;

   json = (const char *)rawbuf;

   if ((t = JsonTokenize(json, rawlen, &r)))
   {
      result = FETCH_NOTFOUND;

      if ((tok = JsonFind(json, t, r, 0, "ttxImg")) >= 0 && (img = JsonString(json, &t[tok])))
      {
         gif = DecodeDataUri(img, &gifsize);
         FreeVec(img);

         // A missing page may come with an error document instead of a GIF
         if (gif && (gifsize < 4 || strncmp((char *)gif, "GIF8", 4) != 0))
         {
            FreeVec(gif);
            gif = NULL;
         }

         if (gif && (sp = AddSubPage(SUBPAGE_IMAGE, gif, gifsize)))
         {
            result = FETCH_OK;

            // Links: "map": {"areas": [{"name": "110-01.HTML", "coords": [...]}]}
            if ((map = JsonFind(json, t, r, 0, "map")) >= 0 &&
                (areas = JsonFind(json, t, r, map, "areas")) >= 0 && t[areas].type == JSMN_ARRAY)
            {
               for (n = 0, k = areas + 1; n < t[areas].size && k < r; n++, k = JsonSkip(t, r, k))
               {
                  if ((tok = JsonFind(json, t, r, k, "name")) < 0 || t[tok].type != JSMN_STRING)
                     continue;

                  if ((coords = JsonFind(json, t, r, k, "coords")) < 0 || t[coords].type != JSMN_ARRAY || t[coords].size != 4)
                     continue;

                  for (m = 0; m < 4; m++)
                     c[m] = atoi(json + t[coords + 1 + m].start);

                  if ((m = atoi(json + t[tok].start)) >= 100 && m <= 899)
                     AddSubPageLink(sp, c[0], c[1], c[2], c[3], m);
               }
            }

            // documentJson.DOCUMENT.NEXT_SUBPAGEREF._attributes.value
            if ((tok = JsonFind(json, t, r, 0, "documentJson")) >= 0 &&
                (tok = JsonFind(json, t, r, tok, "DOCUMENT")) >= 0 &&
                (tok = JsonFind(json, t, r, tok, "NEXT_SUBPAGEREF")) >= 0 &&
                (tok = JsonFind(json, t, r, tok, "_attributes")) >= 0 &&
                (tok = JsonFind(json, t, r, tok, "value")) >= 0 &&
                t[tok].type == JSMN_STRING && GetSubPageCount() < HRT_MAXSUB &&
                ValidId(json + t[tok].start, t[tok].end - t[tok].start, cursub))
            {
               CopyMem((APTR)(json + t[tok].start), hrt_next, 6);
               hrt_next[6] = '\0';
            }
         }
      }
      FreeVec(t);
   }

   base64_cleanup();
   FreeVec(rawbuf);
   return result;
}
/*=*/

/*=----------------------------- HRT_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL HRT_LoadPage(char *page)
{
   char id[HRT_IDLEN];
   int result;

   if (strlen(page) != 3)
      return TRUE;   // No such page

   sprintf(id, "%s-01", page);
   result = FetchSubPage(id);

   SetMoreSubPages(hrt_next[0] != '\0');

   if (result == FETCH_BADDATA)
   {
      SetGaugeStatus(GetString(STR_ERR_PARSE));
      return FALSE;
   }

   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- HRT_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL HRT_LoadNextSubPage(void)
{
   char id[HRT_IDLEN];
   int result;

   if (!hrt_next[0])
      return FALSE;

   strcpy(id, hrt_next);

   if ((result = FetchSubPage(id)) != FETCH_OK)
   {
      strcpy(hrt_next, id);   // Keep it, so that the user can try again
      SetGaugeStatus(result == FETCH_BADDATA ? GetString(STR_ERR_PARSE) : GetString(STR_ERR_FETCH));
      return FALSE;
   }

   SetMoreSubPages(hrt_next[0] != '\0');
   return TRUE;
}
/*=*/
