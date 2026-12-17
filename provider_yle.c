/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_yle.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

Yle Teksti-TV (yle.fi/aihe/tekstitv). The JSON that the site's own page uses,
yle.fi/aihe/yle-ttv/json/subpages?P=<page>_0001, holds every sub-page of a
page as HTML: an <img> with the page as a base64 PNG (720 x 432) and an
image map with the links ("?P=123"). The first sub-page is in data[0].content
("image" and "image_map"), the others in data[0].subpages[].markup. All of it
is JSON-escaped (<, \/, ...). A missing page gives HTTP 404 and
{"meta":{"code":"404"},"data":[]}.
*/

#include "main.h"

#define YLE_URL     "https://yle.fi/aihe/yle-ttv/json/subpages?P=%s_0001"
#define YLE_WIDTH   720
#define YLE_HEIGHT  432

/* Octal escapes keep this file plain ASCII: \344 = a-umlaut */
static const struct IndexEntry yle_index[] =
{
   { "100 - Etusivu",         100 },
   { "101 - Uutiset",         101 },
   { "160 - Talous",          160 },
   { "190 - English",         190 },
   { "199 - P\344\344hakemisto", 199 },
   { "201 - Urheilu",         201 },
   { "300 - Ohjelmat",        300 },
   { "350 - Radiot",          350 },
   { "400 - S\344\344",       400 },
   { "470 - Veikkaus",        470 },
   { "500 - Alueet",          500 },
   { "799 - Svenska",         799 },
   { NULL,                      0 },
};

static BOOL YLE_LoadPage(char *page);

const struct Provider ProviderYLE =
{
   "YLE",
   "Yle Teksti-TV",
   YLE_WIDTH, YLE_HEIGHT,
   yle_index,
   YLE_LoadPage,
   NULL,          // All sub-pages come in one go
   NULL,
   LANG_FI,
};


/*=----------------------------- AddYleSubPage() -----------------------------*
 * Adds a sub-page from the HTML 'img' (holding the base64 PNG) and 'map'     *
 * (holding the image map), which may be the same string.                     *
 *----------------------------------------------------------------------------*/
static BOOL AddYleSubPage(const char *img, const char *map)
{
   struct SubPage *sp;
   ULONG pngsize;
   UBYTE *png;

   if (!(png = DecodeDataUri(img, &pngsize)))
      return FALSE;

   if (!(sp = AddSubPage(SUBPAGE_IMAGE, png, pngsize)))
      return FALSE;

   if (map)
      ParseImageMap(sp, map, NULL, "?P=");   // Links to other sites are skipped

   return TRUE;
}
/*=*/

/*=----------------------------- YLE_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL YLE_LoadPage(char *page)
{
   char urlstr[100];
   UBYTE *rawbuf;
   ULONG rawlen;
   jsmntok_t *t;
   char *json, *img, *map;
   int r, data, first, content, subs, k, n, tok;
   BOOL ok = FALSE;

   NewRawDoFmt(YLE_URL, NULL, urlstr, page);

   // A missing page gives a 404, which may end up here
   if (!(rawbuf = DownloadData(urlstr, &rawlen)))
      return TRUE;

   json = (char *)rawbuf;

   if ((t = JsonTokenize(json, rawlen, &r)))
   {
      ok = TRUE;   // Valid JSON; no "data" entry means no such page

      data = JsonFind(json, t, r, 0, "data");

      if (data >= 0 && t[data].type == JSMN_ARRAY && t[data].size > 0)
      {
         first = data + 1;

         // Sub-page 1
         if ((content = JsonFind(json, t, r, first, "content")) >= 0)
         {
            img = map = NULL;

            if ((tok = JsonFind(json, t, r, content, "image")) >= 0)
               img = JsonString(json, &t[tok]);
            if ((tok = JsonFind(json, t, r, content, "image_map")) >= 0)
               map = JsonString(json, &t[tok]);

            if (img)
               AddYleSubPage(img, map);

            if (img) FreeVec(img);
            if (map) FreeVec(map);
         }

         // Sub-pages 2...
         if ((subs = JsonFind(json, t, r, first, "subpages")) >= 0 && t[subs].type == JSMN_ARRAY)
         {
            for (n = 0, k = subs + 1; n < t[subs].size && k < r; n++, k = JsonSkip(t, r, k))
            {
               if ((tok = JsonFind(json, t, r, k, "markup")) >= 0 && (img = JsonString(json, &t[tok])))
               {
                  AddYleSubPage(img, img);
                  FreeVec(img);
               }
            }
         }
      }
      FreeVec(t);
   }

   base64_cleanup();
   FreeVec(rawbuf);

   if (!ok)
      SetGaugeStatus(GetString(STR_ERR_PARSE));

   return ok;
}
/*=*/
