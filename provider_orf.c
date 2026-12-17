/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_orf.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

ORF TELETEXT (teletext.orf.at), the channels ORF1, ORF2, ORF III and Sport+.
The API that the site uses, afeeds.orf.at/teletext/api/v2/mobile/channels/
<channel>/pages/<page>, lists the sub-pages of a page, each with the address
of its picture ("imageUrl", a 720 x 432 PNG) and its links, given in cells
of 18 x 18 pixels ("coords": row, col, width, height). The picture leaves
out the header row, so its first row is "row" 1. The pictures are
fetched one at a time, when the user asks for them. A page that doesn't
exist gives HTTP 404 and JSON without "subpages".
*/

#include "main.h"

#define ORF_URL     "https://afeeds.orf.at/teletext/api/v2/mobile/channels/%s/pages/%s"
#define ORF_WIDTH   720
#define ORF_HEIGHT  432
#define ORF_CELL    18      // 40 x 24 cells

/* Octal escapes keep this file plain ASCII: \334 = U-umlaut, \326 = O-umlaut, \344 = a-umlaut */
static const struct IndexEntry orf_index[] =
{
   { "100 - \334bersicht",       100 },
   { "101 - Politik",            101 },
   { "112 - \326sterreich",      112 },
   { "126 - International",      126 },
   { "135 - Chronik",            135 },
   { "200 - Sport",              200 },
   { "300 - TV-Programm",        300 },
   { "400 - Kultur & Service",   400 },
   { "600 - Wetter",             600 },
   { "700 - Bundesl\344nder",    700 },
   { "800 - Reise",              800 },
   { "890 - Inhalte A-Z",        890 },
   { NULL,                         0 },
};

/* ORF III and Sport+ are small services with pages of their own */
static const struct IndexEntry orf_small_index[] =
{
   { "100 - \334bersicht",       100 },
   { NULL,                         0 },
};

/* What is kept of the current page, for ORF_LoadNextSubPage() */
static UBYTE     *orf_json = NULL;   // The page's JSON
static jsmntok_t *orf_tok  = NULL;
static int       orf_ntok  = 0;
static int       orf_next  = -1;     // Token of the next sub-page to load
static int       orf_left  = 0;      // Sub-pages not loaded yet

static BOOL ORF_LoadPage(const char *channel, char *page);
static BOOL ORF_LoadNextSubPage(void);
static void ORF_FreePage(void);

static BOOL ORF1_LoadPage(char *page)     { return ORF_LoadPage("orf1", page);      }
static BOOL ORF2_LoadPage(char *page)     { return ORF_LoadPage("orf2", page);      }
static BOOL ORF3_LoadPage(char *page)     { return ORF_LoadPage("orfiii", page);    }
static BOOL ORFSport_LoadPage(char *page) { return ORF_LoadPage("sportplus", page); }

const struct Provider ProviderORF1 =
{
   "ORF1", "ORF TELETEXT (ORF1)", ORF_WIDTH, ORF_HEIGHT, orf_index,
   ORF1_LoadPage, ORF_LoadNextSubPage, ORF_FreePage, LANG_DE,
};

const struct Provider ProviderORF2 =
{
   "ORF2", "ORF TELETEXT (ORF2)", ORF_WIDTH, ORF_HEIGHT, orf_index,
   ORF2_LoadPage, ORF_LoadNextSubPage, ORF_FreePage, LANG_DE,
};

const struct Provider ProviderORF3 =
{
   "ORF3", "ORF III TELETEXT", ORF_WIDTH, ORF_HEIGHT, orf_small_index,
   ORF3_LoadPage, ORF_LoadNextSubPage, ORF_FreePage, LANG_DE,
};

const struct Provider ProviderORFSport =
{
   "ORFSPORT", "ORF SPORT+ TELETEXT", ORF_WIDTH, ORF_HEIGHT, orf_small_index,
   ORFSport_LoadPage, ORF_LoadNextSubPage, ORF_FreePage, LANG_DE,
};


/*=----------------------------- ORF_FreePage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void ORF_FreePage(void)
{
   if (orf_tok)  FreeVec(orf_tok);
   if (orf_json) FreeVec(orf_json);

   orf_tok  = NULL;
   orf_json = NULL;
   orf_ntok = 0;
   orf_next = -1;
   orf_left = 0;
}
/*=*/

/*=----------------------------- GetInt() ------------------------------------*
 * Returns the number in key 'key' of object 'obj', or 'def'.                 *
 *----------------------------------------------------------------------------*/
static LONG GetInt(int obj, const char *key, LONG def)
{
   const char *json = (const char *)orf_json;
   int i = JsonFind(json, orf_tok, orf_ntok, obj, key);

   if (i < 0 || orf_tok[i].type != JSMN_PRIMITIVE)
      return def;

   return atoi(json + orf_tok[i].start);
}
/*=*/

/*=----------------------------- AddLinks() ----------------------------------*
 * Adds the internal links of sub-page object 'obj' to 'sp'.                  *
 *----------------------------------------------------------------------------*/
static void AddLinks(struct SubPage *sp, int obj)
{
   const char *json = (const char *)orf_json;
   int links, k, n, type, coords;
   LONG page, row, col, w, h;

   if ((links = JsonFind(json, orf_tok, orf_ntok, obj, "links")) < 0 || orf_tok[links].type != JSMN_ARRAY)
      return;

   for (n = 0, k = links + 1; n < orf_tok[links].size && k < orf_ntok; n++, k = JsonSkip(orf_tok, orf_ntok, k))
   {
      // Only "internal" links lead to a page; "external" ones are web addresses
      if ((type = JsonFind(json, orf_tok, orf_ntok, k, "type")) < 0 || JsonEq(json, &orf_tok[type], "internal") != 0)
         continue;

      if ((coords = JsonFind(json, orf_tok, orf_ntok, k, "coords")) < 0)
         continue;

      page = GetInt(k, "page", 0);
      row  = GetInt(coords, "row", 0) - 1;   // Row 0 (the header) isn't in the picture
      col  = GetInt(coords, "col", -1);
      w    = GetInt(coords, "width", 0);
      h    = GetInt(coords, "height", 0);

      if (page >= 100 && page <= 899 && row >= 0 && col >= 0 && w > 0 && h > 0)
         AddSubPageLink(sp, col * ORF_CELL, row * ORF_CELL, (col + w) * ORF_CELL - 1, (row + h) * ORF_CELL - 1, page);
   }
}
/*=*/

/*=----------------------------- LoadSubPage() -------------------------------*
 * Downloads the picture of sub-page object 'obj' and adds the sub-page.      *
 *----------------------------------------------------------------------------*/
static BOOL LoadSubPage(int obj)
{
   const char *json = (const char *)orf_json;
   struct SubPage *sp;
   ULONG pnglen;
   UBYTE *png;
   char *url;
   int tok;

   if ((tok = JsonFind(json, orf_tok, orf_ntok, obj, "imageUrl")) < 0 || !(url = JsonString(json, &orf_tok[tok])))
      return FALSE;

   png = DownloadImage(url, &pnglen);
   FreeVec(url);

   if (!png || !(sp = AddSubPage(SUBPAGE_IMAGE, png, pnglen)))
      return FALSE;

   AddLinks(sp, obj);
   return TRUE;
}
/*=*/

/*=----------------------------- ORF_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL ORF_LoadNextSubPage(void)
{
   if (orf_left <= 0 || orf_next < 0 || orf_next >= orf_ntok)
      return FALSE;

   if (!LoadSubPage(orf_next))
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));   // orf_next is kept, so it can be tried again
      return FALSE;
   }

   orf_next = JsonSkip(orf_tok, orf_ntok, orf_next);
   orf_left--;

   SetMoreSubPages(orf_left > 0);
   return TRUE;
}
/*=*/

/*=----------------------------- ORF_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL ORF_LoadPage(const char *channel, char *page)
{
   char urlstr[150];
   ULONG rawlen;
   int subs;

   ORF_FreePage();   // Normally already done by FreeSubPages()

   NewRawDoFmt(ORF_URL, NULL, urlstr, channel, page);

   // A missing page gives a 404, which may end up here
   if (!(orf_json = DownloadData(urlstr, &rawlen)))
      return TRUE;

   if (!(orf_tok = JsonTokenize((char *)orf_json, rawlen, &orf_ntok)))
   {
      ORF_FreePage();
      SetGaugeStatus(GetString(STR_ERR_PARSE));
      return FALSE;
   }

   subs = JsonFind((char *)orf_json, orf_tok, orf_ntok, 0, "subpages");

   if (subs < 0 || orf_tok[subs].type != JSMN_ARRAY || orf_tok[subs].size <= 0)
   {
      ORF_FreePage();
      return TRUE;   // No such page
   }

   orf_next = subs + 1;
   orf_left = orf_tok[subs].size;
   SetSubPageTotal(orf_left);

   if (!ORF_LoadNextSubPage())
   {
      ORF_FreePage();
      return FALSE;
   }

   return TRUE;
}
/*=*/
