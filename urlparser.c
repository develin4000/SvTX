/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : urlparser.c                   =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

Provider-independent part of page loading: the page store holding the
sub-pages of the current page, provider selection and helpers shared by the
providers. The provider-specific parts live in provider_*.c.
*/

/* jsmn's implementation is compiled here; main.h includes it header-only */
#include "jsmn.h"
#include "main.h"
#include "ttxdraw.h"    // ttx_json_unescape()

static const struct Provider *providers[] =
{
   &ProviderSVT, &ProviderNOS, &ProviderYLE,
   &ProviderORF1, &ProviderORF2, &ProviderORF3, &ProviderORFSport,
   &ProviderHRT, &ProviderRTVSLO, &ProviderDR,
   &ProviderARD, &ProviderHRText,
   &ProviderSRF, &ProviderRTS, &ProviderRSI,
   &ProviderRUV,
   NULL,
};
static const struct Provider *provider = &ProviderSVT;

static struct SubPage *subpages = NULL;
static int subpage_count   = 0;
static int subpage_max     = 0;
static int subpage_current = -1;
static BOOL subpage_more   = FALSE;   // The provider has more sub-pages to load
static int subpage_total   = 0;       // Number of sub-pages if known, else 0

static unsigned long decoded_size = 0;
static UBYTE *decdatabuf = NULL;


/*=----------------------------- SetProvider() -------------------------------*
 * Selects the provider used by DownloadAndParse() from now on.               *
 *----------------------------------------------------------------------------*/
void SetProvider(const struct Provider *p)
{
   if (p && p != provider)
   {
      FreeSubPages();   // Lets the old provider free its page state
      provider = p;
   }
}
/*=*/

/*=----------------------------- GetProvider() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
const struct Provider *GetProvider(void)
{
   return provider;
}
/*=*/

/*=----------------------------- FindProvider() ------------------------------*
 * Returns the provider with id 'id' (case doesn't matter), or NULL.          *
 *----------------------------------------------------------------------------*/
const struct Provider *FindProvider(const char *id)
{
   int i;

   for (i = 0; id && providers[i]; i++)
   {
      if (Stricmp((STRPTR)id, (STRPTR)providers[i]->id) == 0)
         return providers[i];
   }
   return NULL;
}
/*=*/

/*=----------------------------- GetProviderByIndex() ------------------------*
 * Returns provider number 'i' (from 0), or NULL after the last one.          *
 *----------------------------------------------------------------------------*/
const struct Provider *GetProviderByIndex(int i)
{
   int n;

   for (n = 0; providers[n] && n < i; n++);

   return (i >= 0) ? providers[n] : NULL;
}
/*=*/

/*=----------------------------- GetDecodedSize() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
unsigned long GetDecodedSize(void)
{
   return decoded_size;
}
/*=*/

/*=----------------------------- GetDecDatabuf() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
UBYTE *GetDecDatabuf(void)
{
   return decdatabuf;
}
/*=*/

/*=----------------------------- DownloadData() ------------------------------*
 * Downloads the whole document at 'url' into a buffer that grows as needed.  *
 * Returns a NUL-terminated buffer (free with FreeVec()) and its length in    *
 * *outlen, or NULL if the download failed or returned no data.               *
 *----------------------------------------------------------------------------*/
UBYTE *DownloadData(STRPTR url, ULONG *outlen)
{
   Object *http;
   UBYTE *buf = NULL, *nbuf;
   ULONG size = 0, cap = 0, ncap;
   LONG chunk;
   BOOL ok = FALSE;

   *outlen = 0;

   if (!(http = NewObject(NULL, "http.stream", MMA_URIStreamName, (LONG)url, TAG_END)))
      return NULL;

   for (;;)
   {
      // Always keep room for one more chunk plus the NUL terminator
      if (cap - size < CHUNK_SIZE + 1)
      {
         ncap = cap ? cap * 2 : URL_INITIAL_SIZE;

         if (ncap > URL_MAX_SIZE)
            break;

         if (!(nbuf = AllocVec(ncap, MEMF_ANY)))
            break;

         if (buf)
         {
            CopyMem(buf, nbuf, size);
            FreeVec(buf);
         }
         buf = nbuf;
         cap = ncap;
      }

      chunk = DoMethod(http, MMM_Pull, 0, (LONG)(buf + size), CHUNK_SIZE);

      if (chunk > 0)
         size += chunk;

      if (chunk < CHUNK_SIZE)
      {
         ok = (MediaGetPort(http, 0, MMA_ErrorCode) == MMERR_END_OF_DATA);
         break;
      }
   }

   DisposeObject(http);

   if (!ok || size == 0)
   {
      if (buf) FreeVec(buf);
      return NULL;
   }

   buf[size] = '\0';
   *outlen = size;
   return buf;
}
/*=*/

/*=----------------------------- DownloadFile() ------------------------------*
 * Like DownloadData(), but the buffer is exactly as large as the data, for   *
 * pictures that are kept in the page store.                                  *
 *----------------------------------------------------------------------------*/
UBYTE *DownloadFile(STRPTR url, ULONG *outlen)
{
   UBYTE *raw, *buf;
   ULONG len;

   *outlen = 0;

   if (!(raw = DownloadData(url, &len)))
      return NULL;

   if ((buf = AllocVec(len, MEMF_ANY)))
   {
      CopyMem(raw, buf, len);
      *outlen = len;
   }

   FreeVec(raw);
   return buf;
}
/*=*/

/*=----------------------------- DownloadImage() -----------------------------*
 * DownloadFile() for a picture: returns NULL unless the data is a GIF, PNG   *
 * or JPEG, so that an error page served in its place is not shown.           *
 *----------------------------------------------------------------------------*/
UBYTE *DownloadImage(STRPTR url, ULONG *outlen)
{
   UBYTE *buf;

   if (!(buf = DownloadFile(url, outlen)))
      return NULL;

   if (*outlen >= 4 &&
       (strncmp((char *)buf, "GIF8", 4) == 0 ||
        (buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') ||
        (buf[0] == 0xFF && buf[1] == 0xD8)))
      return buf;

   FreeVec(buf);
   *outlen = 0;
   return NULL;
}
/*=*/

/*=----------------------------- JsonTokenize() ------------------------------*
 * Parses 'len' bytes of JSON. Returns the tokens (free with FreeVec()) and   *
 * their number in *count, or NULL if it isn't a JSON object.                 *
 *----------------------------------------------------------------------------*/
jsmntok_t *JsonTokenize(const char *json, ULONG len, int *count)
{
   jsmn_parser p;
   jsmntok_t *t;
   int r;

   *count = 0;

   // First pass counts the tokens, second pass fills them in
   jsmn_init(&p);
   r = jsmn_parse(&p, json, len, NULL, 0);

   if (r <= 0 || !(t = AllocVec(r * sizeof(jsmntok_t), MEMF_ANY)))
      return NULL;

   jsmn_init(&p);
   r = jsmn_parse(&p, json, len, t, r);

   if (r <= 0 || t[0].type != JSMN_OBJECT)
   {
      FreeVec(t);
      return NULL;
   }

   *count = r;
   return t;
}
/*=*/

/*=----------------------------- JsonEq() ------------------------------------*
 * Returns 0 if token 'tok' is the string 's'.                                *
 *----------------------------------------------------------------------------*/
int JsonEq(const char *json, jsmntok_t *tok, const char *s)
{
   if (tok->type == JSMN_STRING && (int)strlen(s) == tok->end - tok->start && strncmp(json + tok->start, s, tok->end - tok->start) == 0)
   {
      return 0;
   }
   return -1;
}
/*=*/

/*=----------------------------- JsonSkip() ----------------------------------*
 * Returns the index of the first token after token i and all its children.   *
 *----------------------------------------------------------------------------*/
int JsonSkip(jsmntok_t *t, int count, int i)
{
   int end = t[i].end;

   for (i++; i < count && t[i].start < end; i++);

   return i;
}
/*=*/

/*=----------------------------- JsonFind() ----------------------------------*
 * Returns the index of the value of 'key' in the object at token 'obj', or   *
 * -1 if 'obj' isn't an object or has no such key.                            *
 *----------------------------------------------------------------------------*/
int JsonFind(const char *json, jsmntok_t *t, int count, int obj, const char *key)
{
   int i, n;

   if (obj < 0 || obj >= count || t[obj].type != JSMN_OBJECT)
      return -1;

   for (i = obj + 1, n = 0; n < t[obj].size && i + 1 < count; n++, i = JsonSkip(t, count, i + 1))
   {
      if (JsonEq(json, &t[i], key) == 0)
         return i + 1;
   }
   return -1;
}
/*=*/

/*=----------------------------- JsonString() --------------------------------*
 * Returns the JSON string token 'tok' unescaped (free with FreeVec()), or    *
 * NULL if it isn't a string.                                                 *
 *----------------------------------------------------------------------------*/
char *JsonString(const char *json, jsmntok_t *tok)
{
   char *s;

   if (!tok || tok->type != JSMN_STRING)
      return NULL;

   if ((s = AllocVec(tok->end - tok->start + 1, MEMF_ANY)))
      ttx_json_unescape(json + tok->start, tok->end - tok->start, s);

   return s;
}
/*=*/

/*=----------------------------- DecodeDataUri() -----------------------------*
 * Decodes the base64 data of the first "data:...;base64,..." in 's' (up to   *
 * a '"' or the end of 's'). Returns it (free with FreeVec()), or NULL.       *
 *----------------------------------------------------------------------------*/
UBYTE *DecodeDataUri(const char *s, ULONG *size)
{
   static const char marker[] = "base64,";
   const char *b64, *b64end;
   unsigned long len = 0;
   UBYTE *data;

   *size = 0;

   if (!(b64 = strstr(s, marker)))
      return NULL;

   b64 += sizeof(marker) - 1;

   if (!(b64end = strchr(b64, '"')))
      b64end = b64 + strlen(b64);

   if (b64end == b64 || !(data = base64_decode(b64, b64end - b64, &len)))
      return NULL;

   *size = len;
   return data;
}
/*=*/

/*=----------------------------- HtmlAttr() ----------------------------------*
 * Finds attribute 'attr' (e.g. "href=\"") in the tag tag..tagend. Returns    *
 * its value and length in *len, or NULL.                                     *
 *----------------------------------------------------------------------------*/
const char *HtmlAttr(const char *tag, const char *tagend, const char *attr, ULONG *len)
{
   ULONG alen = strlen(attr);
   char quote = strchr(attr, '\'') ? '\'' : '"';   // The value ends with the quote it starts with
   const char *p, *q;

   for (p = tag; p + alen <= tagend; p++)
   {
      if (strncmp(p, attr, alen) == 0)
      {
         p += alen;
         for (q = p; q < tagend && *q != quote; q++);
         *len = q - p;
         return p;
      }
   }
   return NULL;
}
/*=*/

/*=----------------------------- ParseImageMap() -----------------------------*
 * Adds the <area href="..." coords="x1,y1,x2,y2"> elements between 'html'    *
 * and 'end' (NULL: the end of the string) as links of sub-page 'sp'. Only    *
 * hrefs that start with 'prefix' count; the page number follows it.          *
 * Returns the number of links added.                                         *
 *----------------------------------------------------------------------------*/
int ParseImageMap(struct SubPage *sp, const char *html, const char *end, const char *prefix)
{
   const char *p = html, *tagend, *href, *coords;
   ULONG hlen, clen, plen = strlen(prefix);
   LONG c[4], page;
   char *next;
   int i, n = 0;

   while ((p = strstr(p, "<area")) && (!end || p < end))
   {
      if (!(tagend = strchr(p, '>')))
         break;

      href   = HtmlAttr(p, tagend, "href=\"", &hlen);
      coords = HtmlAttr(p, tagend, "coords=\"", &clen);

      if (href && coords && hlen > plen && strncmp(href, prefix, plen) == 0)
      {
         page = atoi(href + plen);

         for (i = 0, next = (char *)coords; i < 4 && next < coords + clen; i++)
         {
            c[i] = strtol(next, &next, 10);   // Skips spaces before the number
            if (*next == ',') next++;
         }

         if (i == 4 && page >= 100 && page <= 899 && AddSubPageLink(sp, c[0], c[1], c[2], c[3], page))
            n++;
      }
      p = tagend + 1;
   }
   return n;
}
/*=*/

/*=----------------------------- CopyString() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
char *CopyString(const char *src, ULONG len)
{
   char *dst = AllocVec(len + 1, MEMF_ANY);

   if (dst)
   {
      CopyMem((APTR)src, dst, len);
      dst[len] = '\0';
   }
   return dst;
}
/*=*/

/*=----------------------------- AddSubPage() --------------------------------*
 * Appends a sub-page to the current page. The page store takes over 'data'   *
 * (allocated with AllocVec()), also when it fails and returns NULL.          *
 *----------------------------------------------------------------------------*/
struct SubPage *AddSubPage(UBYTE type, UBYTE *data, ULONG size)
{
   struct SubPage *sp, *nsp;
   int nmax;

   if (!data)
      return NULL;

   if (subpage_count == subpage_max)
   {
      nmax = subpage_max ? subpage_max * 2 : 8;

      if (!(nsp = AllocVec(nmax * sizeof(struct SubPage), MEMF_CLEAR)))
      {
         FreeVec(data);
         return NULL;
      }

      if (subpages)
      {
         CopyMem(subpages, nsp, subpage_count * sizeof(struct SubPage));
         FreeVec(subpages);
      }
      subpages    = nsp;
      subpage_max = nmax;
   }

   sp = &subpages[subpage_count++];
   sp->type      = type;
   sp->data      = data;
   sp->size      = size;
   sp->links     = NULL;
   sp->linkcount = 0;
   sp->linkmax   = 0;

   return sp;
}
/*=*/

/*=----------------------------- AddSubPageLink() ----------------------------*
 * Adds a clickable area (pixel coordinates) that opens page 'pos'.           *
 *----------------------------------------------------------------------------*/
BOOL AddSubPageLink(struct SubPage *sp, WORD x1, WORD y1, WORD x2, WORD y2, WORD pos)
{
   MapData *nl;
   int nmax;

   if (!sp)
      return FALSE;

   if (sp->linkcount == sp->linkmax)
   {
      nmax = sp->linkmax ? sp->linkmax * 2 : 16;

      if (!(nl = AllocVec(nmax * sizeof(MapData), MEMF_ANY)))
         return FALSE;

      if (sp->links)
      {
         CopyMem(sp->links, nl, sp->linkcount * sizeof(MapData));
         FreeVec(sp->links);
      }
      sp->links   = nl;
      sp->linkmax = nmax;
   }

   sp->links[sp->linkcount].x1  = x1;
   sp->links[sp->linkcount].y1  = y1;
   sp->links[sp->linkcount].x2  = x2;
   sp->links[sp->linkcount].y2  = y2;
   sp->links[sp->linkcount].pos = pos;
   sp->linkcount++;

   return TRUE;
}
/*=*/

/*=----------------------------- FreeSubPages() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void FreeSubPages(void)
{
   int i;

   if (provider->FreePage)
      provider->FreePage();

   if (subpages)
   {
      for (i = 0; i < subpage_count; i++)
      {
         if (subpages[i].data)  FreeVec(subpages[i].data);
         if (subpages[i].links) FreeVec(subpages[i].links);
      }
      FreeVec(subpages);
   }

   subpages        = NULL;
   subpage_count   = 0;
   subpage_max     = 0;
   subpage_current = -1;
   subpage_more    = FALSE;
   subpage_total   = 0;
   decdatabuf      = NULL;
   decoded_size    = 0;
}
/*=*/

/*=----------------------------- SetMoreSubPages() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void SetMoreSubPages(BOOL more)
{
   subpage_more = more;
}
/*=*/

/*=----------------------------- SetSubPageTotal() ---------------------------*
 * For a provider that loads sub-pages one at a time but knows how many       *
 * there are.                                                                 *
 *----------------------------------------------------------------------------*/
void SetSubPageTotal(int total)
{
   subpage_total = total;
}
/*=*/

/*=----------------------------- GetSubPageTotal() ---------------------------*
 * Returns the number of sub-pages, loaded or not, if known; otherwise the    *
 * number loaded so far.                                                      *
 *----------------------------------------------------------------------------*/
int GetSubPageTotal(void)
{
   return subpage_total > subpage_count ? subpage_total : subpage_count;
}
/*=*/

/*=----------------------------- IsSubPageTotalKnown() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
BOOL IsSubPageTotalKnown(void)
{
   return subpage_total > 0 || !HasMoreSubPages();
}
/*=*/

/*=----------------------------- HasMoreSubPages() ---------------------------*
 * TRUE if the current page has sub-pages that haven't been loaded yet.       *
 *----------------------------------------------------------------------------*/
BOOL HasMoreSubPages(void)
{
   return subpage_more && provider->LoadNextSubPage;
}
/*=*/

/*=----------------------------- LoadMoreSubPages() --------------------------*
 * Loads the next not yet loaded sub-page. Returns TRUE if one was added.     *
 *----------------------------------------------------------------------------*/
BOOL LoadMoreSubPages(void)
{
   int count = subpage_count;

   if (!HasMoreSubPages())
      return FALSE;

   return provider->LoadNextSubPage() && subpage_count > count;
}
/*=*/

/*=----------------------------- GetSubPageCount() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int GetSubPageCount(void)
{
   return subpage_count;
}
/*=*/

/*=----------------------------- GetCurrentSubPage() -------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int GetCurrentSubPage(void)
{
   return subpage_current;
}
/*=*/

/*=----------------------------- GetSubPage() --------------------------------*
 * Returns sub-page 'idx' of the current page, or NULL.                       *
 *----------------------------------------------------------------------------*/
const struct SubPage *GetSubPage(int idx)
{
   if (idx < 0 || idx >= subpage_count)
      return NULL;

   return &subpages[idx];
}
/*=*/

/*=----------------------------- SelectSubPage() -----------------------------*
 * Makes sub-page 'idx' current: its links become the clickable ones (see     *
 * FindSubPageLink()) and an encoded image becomes the decode buffer. An      *
 * invalid index clears both.                                                 *
 *----------------------------------------------------------------------------*/
BOOL SelectSubPage(int idx)
{
   struct SubPage *sp;

   decdatabuf   = NULL;
   decoded_size = 0;

   if (idx < 0 || idx >= subpage_count)
   {
      subpage_current = -1;
      return FALSE;
   }

   subpage_current = idx;
   sp = &subpages[idx];

   if (sp->type == SUBPAGE_IMAGE)
   {
      decdatabuf   = sp->data;
      decoded_size = sp->size;
   }

   return TRUE;
}
/*=*/

/*=----------------------------- FindSubPageLink() ---------------------------*
 * Returns the page that the current sub-page links to at pixel (x, y), in    *
 * the page's own (unscaled) pixels, or 0 if there is no link there.          *
 *----------------------------------------------------------------------------*/
WORD FindSubPageLink(LONG x, LONG y)
{
   const struct SubPage *sp;
   int i;

   if (subpage_current < 0 || subpage_current >= subpage_count)
      return 0;

   sp = &subpages[subpage_current];

   for (i = 0; i < sp->linkcount; i++)
   {
      if (x >= sp->links[i].x1 && x <= sp->links[i].x2 && y >= sp->links[i].y1 && y <= sp->links[i].y2)
         return sp->links[i].pos;
   }

   return 0;
}
/*=*/

/*=----------------------------- DownloadAndParse() --------------------------*
 * Loads page 'searchstring' with the current provider.                       *
 * Returns FALSE (and sets the status text) if the page couldn't be fetched   *
 * or parsed. On success GetSubPageCount() tells how many sub-pages were      *
 * found, 0 meaning that the page doesn't exist. No sub-page is selected.     *
 *----------------------------------------------------------------------------*/
BOOL DownloadAndParse(char *searchstring)
{
   BOOL ok;

   FreeSubPages();

   ok = provider->LoadPage(searchstring);

   if (!ok)
      FreeSubPages();

   return ok;
}
/*=*/
