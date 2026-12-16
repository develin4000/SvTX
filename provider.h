/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : provider.h                    =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-
*/

#ifndef __PROVIDER_H__
#define __PROVIDER_H__

/*
 * A provider is one Teletext service (SVT, NOS, ...). Its LoadPage() fetches
 * a page and hands every sub-page to the shared page store with AddSubPage(),
 * in one of two forms:
 *
 *  SUBPAGE_IMAGE : an encoded picture (GIF, PNG, ...) that the render object
 *                  decodes with datatypes (SVT delivers ready-made GIFs).
 *  SUBPAGE_ARGB  : width x height ARGB pixels (the provider's page size) that
 *                  the provider has drawn itself and that are shown as is.
 *
 * Links are given in pixel coordinates within the page, with
 * AddSubPageLink(). The page area of the window gets the provider's size.
 */

/* A clickable area of a page, in the page's own (unscaled) pixels */
typedef struct MapData
{
   WORD x1;
   WORD y1;
   WORD x2;
   WORD y2;
   WORD pos;            // The page it leads to
} MapData;

#define SUBPAGE_IMAGE  0
#define SUBPAGE_ARGB   1

struct SubPage
{
   UBYTE   type;        // SUBPAGE_IMAGE or SUBPAGE_ARGB
   UBYTE   *data;       // Encoded picture or ARGB pixels (owned by the page store)
   ULONG   size;        // Size of 'data' in bytes
   MapData *links;      // Clickable areas of this sub-page
   int     linkcount;
   int     linkmax;
};

/* One entry of a provider's index (the cycle gadget). A NULL label ends it. */
struct IndexEntry
{
   const char *label;
   WORD       page;
};

struct Provider
{
   const char              *id;      // Short name, e.g. for PROVIDER=NOS
   const char              *name;
   WORD                    width;    // Page size in pixels; SUBPAGE_ARGB
   WORD                    height;   // pages must have exactly this size
   const struct IndexEntry *index;

   /* Fetches page 'page' (e.g. "100") and adds its sub-pages with
      AddSubPage(). Returns FALSE and sets the status text on error.
      Returning TRUE without adding any sub-page means "no such page".
      A provider that loads sub-pages one at a time adds the first one and
      calls SetMoreSubPages(TRUE) if there are more. */
   BOOL (*LoadPage)(char *page);

   /* Optional (NULL if LoadPage() adds all sub-pages): adds the next
      sub-page and updates SetMoreSubPages(). Returns FALSE and sets the
      status text on error. */
   BOOL (*LoadNextSubPage)(void);

   /* Optional: frees what the provider keeps about the current page (e.g.
      for LoadNextSubPage()). Called whenever the page store is cleared. */
   void (*FreePage)(void);

   UBYTE language;   // LANG_... of lang.h, for the user interface strings
};

/* The providers... */
extern const struct Provider ProviderSVT;
extern const struct Provider ProviderNOS;
extern const struct Provider ProviderYLE;
extern const struct Provider ProviderORF1;
extern const struct Provider ProviderORF2;
extern const struct Provider ProviderORF3;
extern const struct Provider ProviderORFSport;
extern const struct Provider ProviderHRT;
extern const struct Provider ProviderRTVSLO;
extern const struct Provider ProviderDR;
extern const struct Provider ProviderARD;
extern const struct Provider ProviderHRText;
extern const struct Provider ProviderSRF;
extern const struct Provider ProviderRTS;
extern const struct Provider ProviderRSI;
extern const struct Provider ProviderRUV;

/* Provider selection (urlparser.c) */
void SetProvider(const struct Provider *);
const struct Provider *GetProvider(void);
const struct Provider *FindProvider(const char *id);
const struct Provider *GetProviderByIndex(int);

/* Page store, for use by the providers (urlparser.c) */
struct SubPage *AddSubPage(UBYTE type, UBYTE *data, ULONG size);
void SetMoreSubPages(BOOL);
void SetSubPageTotal(int);
BOOL AddSubPageLink(struct SubPage *, WORD x1, WORD y1, WORD x2, WORD y2, WORD pos);

/* Helpers shared by the providers (urlparser.c) */
UBYTE *DownloadData(STRPTR url, ULONG *outlen);
UBYTE *DownloadFile(STRPTR url, ULONG *outlen);
UBYTE *DownloadImage(STRPTR url, ULONG *outlen);
UBYTE *DecodeDataUri(const char *s, ULONG *size);
const char *HtmlAttr(const char *tag, const char *tagend, const char *attr, ULONG *len);
int ParseImageMap(struct SubPage *sp, const char *html, const char *end, const char *prefix);
char *CopyString(const char *src, ULONG len);
jsmntok_t *JsonTokenize(const char *json, ULONG len, int *count);
int JsonEq(const char *json, jsmntok_t *tok, const char *s);
int JsonSkip(jsmntok_t *t, int count, int i);
int JsonFind(const char *json, jsmntok_t *t, int count, int obj, const char *key);
char *JsonString(const char *json, jsmntok_t *tok);

#endif // __PROVIDER_H__
