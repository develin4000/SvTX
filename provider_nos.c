/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : provider_nos.c                =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-

NOS Teletekst (nos.nl/teletekst). Every sub-page is a JSON document at
teletekst-data.nos.nl/json/<page>[-<sub>] whose "content" is the page as
HTML text, drawn here with ttxdraw.c. Sub-pages are chained through
"nextSubPage" and fetched one at a time, when the user asks for them.
A page that doesn't exist gives HTTP 404 with an empty body.
*/

#include "main.h"
#include "ttxdraw.h"

#define NOS_URL         "https://teletekst-data.nos.nl/json/%s"
#define NOS_MAXSUB      50    // Stop following "nextSubPage" after this many
#define NOS_IDLEN       16

#define FETCH_OK        0
#define FETCH_NOTFOUND  1
#define FETCH_BADDATA   2

static const struct IndexEntry nos_index[] =
{
   { "100 - Voorpagina",   100 },
   { "101 - Nieuws",       101 },
   { "200 - Televisie",    200 },
   { "250 - Radio",        250 },
   { "501 - Financieel",   501 },
   { "601 - Sport",        601 },
   { "702 - Weer",         702 },
   { "730 - Verkeer",      730 },
   { "801 - Voetbal",      801 },
   { NULL,                   0 },
};

static BOOL NOS_LoadPage(char *page);
static BOOL NOS_LoadNextSubPage(void);

const struct Provider ProviderNOS =
{
   "NOS",
   "NOS Teletekst",
   TTX_WIDTH, TTX_HEIGHT,
   nos_index,
   NOS_LoadPage,
   NOS_LoadNextSubPage,
   NULL,
   LANG_NL,
};

static char nos_next[NOS_IDLEN];   // Id of the next sub-page ("100-2"), or ""


/*=----------------------------- NOS_Link() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void NOS_Link(void *userdata, int x1, int y1, int x2, int y2, int page)
{
   AddSubPageLink((struct SubPage *)userdata, x1, y1, x2, y2, page);
}
/*=*/

/*=----------------------------- SetNext() -----------------------------------*
 * Remembers the next sub-page id, if it looks like one ("123-4").            *
 *----------------------------------------------------------------------------*/
static void SetNext(const char *id, int len)
{
   int i;

   nos_next[0] = '\0';

   if (len <= 0 || len >= NOS_IDLEN || GetSubPageCount() >= NOS_MAXSUB)
      return;

   for (i = 0; i < len; i++)
   {
      if (!((id[i] >= '0' && id[i] <= '9') || id[i] == '-'))
         return;
   }

   CopyMem((APTR)id, nos_next, len);
   nos_next[len] = '\0';
}
/*=*/

/*=----------------------------- FetchSubPage() ------------------------------*
 * Fetches sub-page 'id' ("100" or "100-2"), draws it and adds it to the      *
 * page store. Updates nos_next.                                              *
 *----------------------------------------------------------------------------*/
static int FetchSubPage(const char *id)
{
   char urlstr[100];
   UBYTE *rawbuf, *pixels;
   ULONG rawlen;
   jsmntok_t *t;
   jsmntok_t *content = NULL, *next = NULL;
   struct SubPage *sp;
   char *html;
   ULONG htmllen;
   int r, i, result = FETCH_BADDATA;

   nos_next[0] = '\0';

   NewRawDoFmt(NOS_URL, NULL, urlstr, id);

   // A missing page gives an empty 404, which ends up here too
   if (!(rawbuf = DownloadData(urlstr, &rawlen)))
      return FETCH_NOTFOUND;

   if ((t = JsonTokenize((char *)rawbuf, rawlen, &r)))
   {
      // Top level: "key": value pairs
      for (i = 1; i + 1 < r; i = JsonSkip(t, r, i + 1))
      {
         if (JsonEq((char *)rawbuf, &t[i], "content") == 0 && t[i + 1].type == JSMN_STRING)
            content = &t[i + 1];
         else if (JsonEq((char *)rawbuf, &t[i], "nextSubPage") == 0 && t[i + 1].type == JSMN_STRING)
            next = &t[i + 1];
      }

      if (content && (html = AllocVec(content->end - content->start + 1, MEMF_ANY)))
      {
         htmllen = ttx_json_unescape((char *)rawbuf + content->start, content->end - content->start, html);

         if ((pixels = AllocVec(TTX_WIDTH * TTX_HEIGHT * 4, MEMF_ANY)))
         {
            // The page store owns the pixels from here on, also on failure
            if ((sp = AddSubPage(SUBPAGE_ARGB, pixels, TTX_WIDTH * TTX_HEIGHT * 4)))
            {
               ttx_render_html(html, htmllen, sp->data, NOS_Link, sp);
               result = FETCH_OK;

               if (next)
                  SetNext((char *)rawbuf + next->start, next->end - next->start);
            }
         }
         FreeVec(html);
      }
      FreeVec(t);
   }

   FreeVec(rawbuf);
   return result;
}
/*=*/

/*=----------------------------- NOS_LoadPage() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL NOS_LoadPage(char *page)
{
   int result = FetchSubPage(page);

   SetMoreSubPages(nos_next[0] != '\0');

   if (result == FETCH_BADDATA)
   {
      SetGaugeStatus(GetString(STR_ERR_PARSE));
      return FALSE;
   }

   return TRUE;   // FETCH_NOTFOUND: no sub-pages, i.e. no such page
}
/*=*/

/*=----------------------------- NOS_LoadNextSubPage() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static BOOL NOS_LoadNextSubPage(void)
{
   char id[NOS_IDLEN];
   int result;

   if (!nos_next[0])
      return FALSE;

   strcpy(id, nos_next);
   result = FetchSubPage(id);

   if (result != FETCH_OK)
   {
      // Keep the link so that the user can try again
      strcpy(nos_next, id);
      SetGaugeStatus(result == FETCH_NOTFOUND ? GetString(STR_ERR_FETCH) : GetString(STR_ERR_PARSE));
      return FALSE;
   }

   SetMoreSubPages(nos_next[0] != '\0');
   return TRUE;
}
/*=*/
