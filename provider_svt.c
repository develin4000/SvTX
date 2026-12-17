/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_svt.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

SVT Text (svt.se/text-tv). Every page is an HTML document with a JSON
<script> element whose "subPages" array holds, per sub-page, a ready-made
GIF ("gifAsBase64") and an HTML image map ("imageMap") with the links.
*/

#include "main.h"

#define MAP_NONE 0
#define MAP_CORD 1
#define MAP_HREF 2
#define MAP_DONE 3

/* Octal escapes keep this file plain ASCII: \345 = a-ring, \344 = a-umlaut */
static const struct IndexEntry svt_index[] =
{
   { "100 - Nyheter",              100 },
   //{ "200 - Ekonomi",            200 },
   { "300 - Sport",                300 },
   { "330 - Resultatb\366rsen",    330 },
   { "377 - M\345lservice",        377 },
   { "400 - V\344dder",            400 },
   { "500 - Blandat",              500 },
   { "600 - P\345 TV",             600 },
   { "700 - Inneh\345ll",          700 },
   { "800 - UR",                   800 },
   { NULL,                           0 },
};

static BOOL SVT_LoadPage(char *page);

const struct Provider ProviderSVT =
{
   "SVT",
   "SVT Text",
   520, 400,      // Size of SVT's GIFs
   svt_index,
   SVT_LoadPage,
   NULL,          // All sub-pages come in one go
   NULL,
   LANG_SV,
};


/*=----------------------------- FindJson() ----------------------------------*
 * Locates the JSON embedded in the page's <script type="application/json">   *
 * element. Returns a pointer into 'html' and the length in *jsonlen.         *
 *----------------------------------------------------------------------------*/
static char *FindJson(char *html, ULONG *jsonlen)
{
   static const char starttag[] = "type=\"application/json\">";
   char *start, *end;

   *jsonlen = 0;

   if (!(start = strstr(html, starttag)))
      return NULL;

   start += sizeof(starttag) - 1;

   if (!(end = strstr(start, "</script>")))
      return NULL;

   *jsonlen = end - start;
   return start;
}
/*=*/

/*=----------------------------- ParseCoords() -------------------------------*
 * Parses "x1,y1,x2,y2" into c[0..3].                                         *
 *----------------------------------------------------------------------------*/
static void ParseCoords(char *inputdata, WORD *c)
{
   char *sch, *sptr;
   unsigned int pos = 0;

   sch = strtok_r(inputdata, ",", &sptr);

   while (sch != NULL)
   {
      if (pos < 4)
         c[pos] = atoi(sch);

      pos++;
      sch = strtok_r(NULL, ",", &sptr);
   }
}
/*=*/

/*=----------------------------- ParseSvtMap() -------------------------------*
 * Adds the areas of the (still escaped) image map HTML in 'inputdata' as     *
 * links of sub-page 'sp'. Tokenizes 'inputdata' in place.                    *
 *----------------------------------------------------------------------------*/
static void ParseSvtMap(struct SubPage *sp, char *inputdata, char *coordstag, char *hreftag)
{
   WORD c[4] = { 0, 0, 0, 0 }, ppos = 0;
   char tags = MAP_NONE, tagdone = MAP_NONE;
   char *sch, *sptr;

   sch = strtok_r(inputdata, "\"", &sptr);

   while (sch != NULL)
   {
      if (tags == MAP_CORD)
      {
         ParseCoords(sch, c);
         tagdone |= MAP_CORD;
         tags = MAP_NONE;
      }
      else if (tags == MAP_HREF)
      {
         ppos = atoi(sch);
         tagdone |= MAP_HREF;
         tags = MAP_NONE;
      }
      else   // MAP_NONE
      {
         if (strcmp(coordstag, sch) == 0)
            tags = MAP_CORD;
         else if (strcmp(hreftag, sch) == 0)
            tags = MAP_HREF;
      }

      if (tagdone == MAP_DONE)
      {
         AddSubPageLink(sp, c[0], c[1], c[2], c[3], ppos);
         tagdone = MAP_NONE;
      }
      sch = strtok_r(NULL, "\"", &sptr);
   }
}
/*=*/

/*=----------------------------- ParseSubPages() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL ParseSubPages(const char *json, jsmntok_t *t, int r)
{
   int i, j, k, n, s, objend;
   jsmntok_t *giftok, *maptok;
   struct SubPage *sp;
   UBYTE *gif;
   unsigned long gifsize;
   char *map;

   // Find the "subPages" array
   for (i = 1; i + 1 < r; i++)
   {
      if (JsonEq(json, &t[i], "subPages") == 0 && t[i + 1].type == JSMN_ARRAY)
         break;
   }

   if (i + 1 >= r)
      return TRUE;   // No sub-pages, i.e. the page doesn't exist

   n = t[i + 1].size;
   k = i + 2;        // First element of the array

   for (s = 0; s < n && k < r; s++)
   {
      objend = JsonSkip(t, r, k);

      if (t[k].type == JSMN_OBJECT)
      {
         giftok = maptok = NULL;

         for (j = k + 1; j + 1 < objend; j++)
         {
            if (JsonEq(json, &t[j], "gifAsBase64") == 0 && t[j + 1].type == JSMN_STRING && !giftok)
               giftok = &t[++j];
            else if (JsonEq(json, &t[j], "imageMap") == 0 && t[j + 1].type == JSMN_STRING && !maptok)
               maptok = &t[++j];
         }

         if (giftok)
         {
            gifsize = 0;
            gif = base64_decode(json + giftok->start, giftok->end - giftok->start, &gifsize);

            if (gif && (sp = AddSubPage(SUBPAGE_IMAGE, gif, gifsize)) && maptok)
            {
               if ((map = CopyString(json + maptok->start, maptok->end - maptok->start)))
               {
                  ParseSvtMap(sp, map, " COORDS=\\", " HREF=\\");
                  FreeVec(map);
               }
            }
         }
      }

      k = objend;
   }

   return TRUE;
}
/*=*/

/*=----------------------------- SVT_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL SVT_LoadPage(char *page)
{
   jsmntok_t *t;
   char urlstr[500];
   UBYTE *rawbuf;
   ULONG rawlen, jsonlen;
   char *json;
   int r;
   BOOL ok = FALSE;

   NewRawDoFmt("https://www.svt.se/text-tv/%s", NULL, urlstr, page);

   if (!(rawbuf = DownloadData(urlstr, &rawlen)))
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));
      return FALSE;
   }

   if ((json = FindJson((char *)rawbuf, &jsonlen)))
   {
      if ((t = JsonTokenize(json, jsonlen, &r)))
      {
         ok = ParseSubPages(json, t, r);
         FreeVec(t);
      }
   }

   base64_cleanup();
   FreeVec(rawbuf);

   if (!ok)
      SetGaugeStatus(GetString(STR_ERR_PARSE));

   return ok;
}
/*=*/
