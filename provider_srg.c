/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : provider_srg.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

SRG SSR Teletext (www.teletext.ch): SRF 1, RTS 1 and RSI LA 1. The API that
the site uses, api.teletext.ch/channels/<channel>/pages/<page>, lists the
sub-pages of a page ("subpages", each with its "subpageNumber", 0 if there
is only one) and their links, given in cells of 16 x 20 pixels ("page",
"row", "col", "width", "height"; links without a page lead to the next
sub-page and are skipped). The picture of a sub-page is the GIF
online/pics/medium/<channel>_<page>-<subpage>.gif, 640 x 460, without the
header row, so its first row is "row" 1. The pictures are fetched one at a
time, when the user asks for them. A page that doesn't exist gives HTTP
404 and JSON without "subpages". The channels SRF zwei, SRF info, RTS 2
and RSI LA 2 have the same pages, apart from what is on air now.
*/

#include "main.h"

#define SRG_URL     "https://api.teletext.ch/channels/%s/pages/%s"
#define SRG_PICURL  "https://api.teletext.ch/online/pics/medium/%s_%s-%ld.gif"
#define SRG_WIDTH   640
#define SRG_HEIGHT  460
#define SRG_CELL_W  16      // 40 x 23 cells
#define SRG_CELL_H  20

/* Octal escapes keep this file plain ASCII: \374 = u-umlaut, \351 = e-acute */
static const struct IndexEntry srf_index[] =
{
   { "100 - Startseite",         100 },
   { "101 - Kurz\374bersicht",   101 },
   { "104 - Inland",             104 },
   { "130 - Ausland",            130 },
   { "150 - Wirtschaft",         150 },
   { "180 - Sport",              180 },
   { "500 - Meteo",              500 },
   { "700 - TV & Radio",         700 },
   { NULL,                         0 },
};

static const struct IndexEntry rts_index[] =
{
   { "100 - Accueil",            100 },
   { "101 - Index",              101 },
   { "104 - Suisse",             104 },
   { "130 - Etranger",           130 },
   { "150 - Economie",           150 },
   { "180 - Sport",              180 },
   { "500 - M\351t\351o",        500 },
   { "700 - TV & Radio",         700 },
   { NULL,                         0 },
};

static const struct IndexEntry rsi_index[] =
{
   { "100 - Pagina iniziale",    100 },
   { "101 - Indice",             101 },
   { "104 - Svizzera",           104 },
   { "125 - Ticino & Grigioni",  125 },
   { "145 - Estero",             145 },
   { "180 - Sport",              180 },
   { "500 - Meteo",              500 },
   { "700 - TV & Radio",         700 },
   { NULL,                         0 },
};

/* What is kept of the current page, for SRG_LoadNextSubPage() */
static UBYTE      *srg_json    = NULL;   // The page's JSON
static jsmntok_t  *srg_tok     = NULL;
static int        srg_ntok     = 0;
static int        srg_next     = -1;     // Token of the next sub-page to load
static int        srg_left     = 0;      // Sub-pages not loaded yet
static const char *srg_channel = NULL;
static char       srg_page[4];

static BOOL SRG_LoadPage(const char *channel, char *page);
static BOOL SRG_LoadNextSubPage(void);
static void SRG_FreePage(void);

static BOOL SRF_LoadPage(char *page) { return SRG_LoadPage("SRF1", page);   }
static BOOL RTS_LoadPage(char *page) { return SRG_LoadPage("RTSUn", page);  }
static BOOL RSI_LoadPage(char *page) { return SRG_LoadPage("RSILA1", page); }

const struct Provider ProviderSRF =
{
   "SRF", "SRF Teletext (SRF 1)", SRG_WIDTH, SRG_HEIGHT, srf_index,
   SRF_LoadPage, SRG_LoadNextSubPage, SRG_FreePage, LANG_DE,
};

const struct Provider ProviderRTS =
{
   "RTS", "RTS T\351l\351texte (RTS 1)", SRG_WIDTH, SRG_HEIGHT, rts_index,
   RTS_LoadPage, SRG_LoadNextSubPage, SRG_FreePage, LANG_FR,
};

const struct Provider ProviderRSI =
{
   "RSI", "RSI Televideo (LA 1)", SRG_WIDTH, SRG_HEIGHT, rsi_index,
   RSI_LoadPage, SRG_LoadNextSubPage, SRG_FreePage, LANG_IT,
};


/*=----------------------------- SRG_FreePage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void SRG_FreePage(void)
{
   if (srg_tok)  FreeVec(srg_tok);
   if (srg_json) FreeVec(srg_json);

   srg_tok  = NULL;
   srg_json = NULL;
   srg_ntok = 0;
   srg_next = -1;
   srg_left = 0;
}
/*=*/

/*=----------------------------- GetInt() ------------------------------------*
 * Returns the number in key 'key' of object 'obj', or 'def' (also for null). *
 *----------------------------------------------------------------------------*/
static LONG GetInt(int obj, const char *key, LONG def)
{
   const char *json = (const char *)srg_json;
   int i = JsonFind(json, srg_tok, srg_ntok, obj, key);

   if (i < 0 || srg_tok[i].type != JSMN_PRIMITIVE || json[srg_tok[i].start] == 'n')
      return def;

   return atoi(json + srg_tok[i].start);
}
/*=*/

/*=----------------------------- AddLinks() ----------------------------------*
 * Adds the links of the "links" array in sub-page object 'obj' to 'sp'.      *
 *----------------------------------------------------------------------------*/
static void AddLinks(struct SubPage *sp, int obj)
{
   const char *json = (const char *)srg_json;
   int info, links, k, n;
   LONG page, row, col, w, h;

   if ((info = JsonFind(json, srg_tok, srg_ntok, obj, "ep1Info")) < 0)
      return;

   if ((links = JsonFind(json, srg_tok, srg_ntok, info, "links")) < 0 || srg_tok[links].type != JSMN_ARRAY)
      return;

   for (n = 0, k = links + 1; n < srg_tok[links].size && k < srg_ntok; n++, k = JsonSkip(srg_tok, srg_ntok, k))
   {
      page = GetInt(k, "page", 0);
      row  = GetInt(k, "row", 0) - 1;   // Row 0 (the header) isn't in the picture
      col  = GetInt(k, "col", -1);
      w    = GetInt(k, "width", 0);
      h    = GetInt(k, "height", 0);

      if (page >= 100 && page <= 899 && row >= 0 && col >= 0 && w > 0 && h > 0)
         AddSubPageLink(sp, col * SRG_CELL_W, row * SRG_CELL_H, (col + w) * SRG_CELL_W - 1, (row + h) * SRG_CELL_H - 1, page);
   }
}
/*=*/

/*=----------------------------- LoadSubPage() -------------------------------*
 * Downloads the picture of sub-page object 'obj' and adds the sub-page.      *
 *----------------------------------------------------------------------------*/
static BOOL LoadSubPage(int obj)
{
   struct SubPage *sp;
   char urlstr[150];
   ULONG giflen;
   UBYTE *gif;

   NewRawDoFmt(SRG_PICURL, NULL, urlstr, srg_channel, srg_page, GetInt(obj, "subpageNumber", 0));

   if (!(gif = DownloadImage(urlstr, &giflen)) || !(sp = AddSubPage(SUBPAGE_IMAGE, gif, giflen)))
      return FALSE;

   AddLinks(sp, obj);
   return TRUE;
}
/*=*/

/*=----------------------------- SRG_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL SRG_LoadNextSubPage(void)
{
   if (srg_left <= 0 || srg_next < 0 || srg_next >= srg_ntok)
      return FALSE;

   if (!LoadSubPage(srg_next))
   {
      SetGaugeStatus(GetString(STR_ERR_FETCH));   // srg_next is kept, so it can be tried again
      return FALSE;
   }

   srg_next = JsonSkip(srg_tok, srg_ntok, srg_next);
   srg_left--;

   SetMoreSubPages(srg_left > 0);
   return TRUE;
}
/*=*/

/*=----------------------------- SRG_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL SRG_LoadPage(const char *channel, char *page)
{
   char urlstr[150];
   ULONG rawlen;
   int subs;

   SRG_FreePage();   // Normally already done by FreeSubPages()

   if (strlen(page) != 3)
      return TRUE;   // No such page

   srg_channel = channel;
   strcpy(srg_page, page);

   NewRawDoFmt(SRG_URL, NULL, urlstr, channel, page);

   // A missing page gives a 404, which may end up here
   if (!(srg_json = DownloadData(urlstr, &rawlen)))
      return TRUE;

   if (!(srg_tok = JsonTokenize((char *)srg_json, rawlen, &srg_ntok)))
   {
      SRG_FreePage();
      SetGaugeStatus(GetString(STR_ERR_PARSE));
      return FALSE;
   }

   subs = JsonFind((char *)srg_json, srg_tok, srg_ntok, 0, "subpages");

   if (subs < 0 || srg_tok[subs].type != JSMN_ARRAY || srg_tok[subs].size <= 0)
   {
      SRG_FreePage();
      return TRUE;   // No such page
   }

   srg_next = subs + 1;
   srg_left = srg_tok[subs].size;
   SetSubPageTotal(srg_left);

   if (!SRG_LoadNextSubPage())
   {
      SRG_FreePage();
      return FALSE;
   }

   return TRUE;
}
/*=*/
