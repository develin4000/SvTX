/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : main.c                        =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

gcc main.c rendermcc.c urlparser.c provider_svt.c provider_nos.c provider_yle.c provider_orf.c provider_hrt.c provider_rtvslo.c provider_dr.c provider_ard.c provider_hrtext.c provider_srg.c provider_ruv.c ttxdraw.c lang.c base64.c -o SvTX -noixemul

*/

#include "main.h"

LONG __stack = 32768;

struct Library       *MUIMasterBase  = NULL;
struct GfxBase       *GfxBase        = NULL;
struct Library       *IconBase       = NULL;
struct Library       *CyberGfxBase   = NULL;
struct IntuitionBase *IntuitionBase  = NULL;
struct Library       *HttpStreamBase = NULL;
struct Library       *DataTypesBase  = NULL;
struct Library       *UtilityBase    = NULL;

struct DiskObject    *svtx_icon      = NULL;  // The program's icon, shown when iconified


/*=----------------------------- init() --------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
BOOL init(void)
{
   if (!(IconBase = (struct Library *)OpenLibrary("icon.library", 37L))) return FALSE;
   if (!(GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37L))) return FALSE;
   if (!(IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37L))) return FALSE;
   if (!(CyberGfxBase = (struct Library *)OpenLibrary("cybergraphics.library", 41L))) return FALSE;
   if (!(MUIMasterBase = OpenLibrary(MUIMASTER_NAME, MUIMASTER_VMIN))) return FALSE;
   if (!(UtilityBase = (struct Library *)OpenLibrary("utility.library", 39))) return FALSE;
   if (!(DataTypesBase = (struct Library *)OpenLibrary("datatypes.library", 39L))) return FALSE;
   if (!(HttpStreamBase = OpenLibrary("multimedia/http.stream", 52))) return FALSE;

   if (!(render_mcc = Init_Render())) return FALSE;

   // No icon (e.g. started from a Shell elsewhere): MUI uses its default one
   svtx_icon = GetDiskObject("PROGDIR:SvTX");

   return TRUE;
}
/*=*/

/*=----------------------------- cleanup() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void cleanup(void)
{
   if (app) MUI_DisposeObject(app);
   if (svtx_icon) FreeDiskObject(svtx_icon);   // After the application, which uses it
   if (render_mcc) Cleanup_Render(render_mcc);
   FreeSubPages();
   base64_cleanup();

   if (HttpStreamBase) CloseLibrary((struct Library *) HttpStreamBase);
   if (DataTypesBase) CloseLibrary((struct Library *) DataTypesBase);
   if (UtilityBase) CloseLibrary((struct Library *) UtilityBase);
   if (MUIMasterBase) CloseLibrary(MUIMasterBase);
   if (CyberGfxBase) CloseLibrary((struct Library *) CyberGfxBase);
   if (IntuitionBase) CloseLibrary((struct Library *) IntuitionBase);
   if (IconBase) CloseLibrary((struct Library *) IconBase);
   if (GfxBase) CloseLibrary((struct Library *) GfxBase);
}
/*=*/

static WORD current_page = 100;

/* Pages viewed before the current one, newest last */
#define HISTORY_MAX 32
static WORD history_back[HISTORY_MAX];
static int  history_nback = 0;
static BOOL history_none  = TRUE;   // No page shown yet: nothing to go back to

/*=----------------------------- ShowSubPage() -------------------------------*
 * Shows sub-page 'idx' of the current page (an invalid index clears the      *
 * view) and updates the sub-page controls.                                   *
 *----------------------------------------------------------------------------*/
void ShowSubPage(int idx)
{
   static char subtxt[32];
   char tmpgauge[64];
   int count = GetSubPageTotal();
   const char *plus = IsSubPageTotalKnown() ? "" : "+";   // More to load, number unknown
   BOOL ok   = SelectSubPage(idx);
   const struct SubPage *sp = ok ? GetSubPage(idx) : NULL;

   if (sp && sp->type == SUBPAGE_ARGB)
   {
      // Already drawn by the provider, no decoding needed
      DoMethod(render_obj, MUIM_SetPixels, sp->data, GetProvider()->width, GetProvider()->height);
   }
   else
   {
      // Encoded picture (or nothing at all): decode it with datatypes
      DoMethod(render_obj, MUIM_SetDecdata);
      DoMethod(render_obj, MUIM_SetDecsize);
      DoMethod(render_obj, MUIM_DecodeImage);
   }
   MUI_Redraw(render_obj, MADF_DRAWOBJECT);

   // "+" means that the provider has more sub-pages, loaded on demand
   if (ok && (count > 1 || *plus))
   {
      sprintf(subtxt, "%d/%d%s", idx + 1, count, plus);
      set(txt_sub, MUIA_Text_Contents, subtxt);

      // Enable the group first, then the individual buttons
      //set(grp_sub, MUIA_Disabled, FALSE);
      //set(but_subprev, MUIA_Disabled, idx == 0);
      //set(but_subnext, MUIA_Disabled, idx == count - 1);

      snprintf(tmpgauge, sizeof(tmpgauge), GetString(STR_PAGE_SUB), current_page, idx + 1, count, plus);
      SetGaugeStatus(tmpgauge);
   }
   else
   {
      set(txt_sub, MUIA_Text_Contents, ok ? "1/1" : "-");
      //set(grp_sub, MUIA_Disabled, TRUE);

      if (ok)
      {
         snprintf(tmpgauge, sizeof(tmpgauge), GetString(STR_PAGE), current_page);
         SetGaugeStatus(tmpgauge);
      }
   }
}
/*=*/

/*=----------------------------- PushHistory() -------------------------------*
 * Adds 'page' to the end of a history list; the oldest one goes if it is     *
 * full.                                                                      *
 *----------------------------------------------------------------------------*/
static void PushHistory(WORD *list, int *n, WORD page)
{
   if (*n == HISTORY_MAX)
   {
      memmove(list, list + 1, (HISTORY_MAX - 1) * sizeof(WORD));
      (*n)--;
   }
   list[(*n)++] = page;
}
/*=*/

/*=----------------------------- ClearHistory() ------------------------------*
 * Forgets the pages viewed so far, for example on a new provider.            *
 *----------------------------------------------------------------------------*/
static void ClearHistory(void)
{
   history_nback = 0;
   history_none  = TRUE;
}
/*=*/

static void ShowPage(WORD pos);

/*=----------------------------- OpenPageLink() ------------------------------*
 * Opens page 'pos' and remembers the page shown before it, like a web        *
 * browser.                                                                   *
 *----------------------------------------------------------------------------*/
void OpenPageLink(WORD pos)
{
   if ((pos <100) || pos >899)
      pos = 100;

   if (!history_none && pos != current_page)
      PushHistory(history_back, &history_nback, current_page);

   ShowPage(pos);
}
/*=*/

/*=----------------------------- HistoryBack() -------------------------------*
 * Goes back to the page viewed before (the back mouse button).               *
 *----------------------------------------------------------------------------*/
void HistoryBack(void)
{
   if (history_nback <= 0)
      return;

   ShowPage(history_back[--history_nback]);
}
/*=*/

/*=----------------------------- ShowPage() ----------------------------------*
 * Loads and shows page 'pos' (100-899), without touching the history.        *
 *----------------------------------------------------------------------------*/
static void ShowPage(WORD pos)
{
   char posstr[8];
   char tmpgauge[64];

   current_page = pos;
   history_none = FALSE;

   sprintf(posstr, "%d", pos);
   snprintf(tmpgauge, sizeof(tmpgauge), GetString(STR_OPENING_PAGE), pos);

   set(grp_status, MUIA_Disabled, TRUE);
   //set(grp_sub, MUIA_Disabled, TRUE);
   set(str_page, MUIA_String_Contents, posstr);
   SetGaugeStatus(tmpgauge);

   if (DownloadAndParse(posstr))
   {
      if (GetSubPageCount() > 0)
         ShowSubPage(0);
      else
      {
         ShowSubPage(-1);
         snprintf(tmpgauge, sizeof(tmpgauge), GetString(STR_NOT_FOUND), pos);
         SetGaugeStatus(tmpgauge);
      }
   }
   else
      ShowSubPage(-1);   // Error text is already set by DownloadAndParse()

   set(grp_status, MUIA_Disabled, FALSE);

   // After the group: an older MUI passes the group's state on to its children
   set(but_prev, MUIA_Disabled, pos <= 100);
   set(but_next, MUIA_Disabled, pos >= 899);
}
/*=*/

/*=----------------------------- SetGaugeStatus() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void SetGaugeStatus(const char *newstring)
{
   set(gau_info, MUIA_Gauge_InfoText, newstring);
}
/*=*/


/*=----------------------------- BuildIndex() --------------------------------*
 * Fills the cycle gadget's entries from the current provider's index.        *
 *----------------------------------------------------------------------------*/
static int BuildIndex(void)
{
   const struct IndexEntry *ie = GetProvider()->index;
   int n;

   snprintf(cycle_title, sizeof(cycle_title), "\33b%s", GetString(STR_INDEX));
   cycle_index[0] = cycle_title;

   for (n = 0; ie && ie[n].label && n < MAX_INDEX; n++)
   {
      snprintf(cycle_labels[n], sizeof(cycle_labels[n]), "\33l%s", ie[n].label);
      cycle_index[n + 1] = cycle_labels[n];
   }
   cycle_index[n + 1] = NULL;

   return n;
}
/*=*/

/*=----------------------------- NewIndexCycle() -----------------------------*
 * Creates the index cycle gadget for the current provider.                   *
 *----------------------------------------------------------------------------*/
static Object *NewIndexCycle(void)
{
   BuildIndex();

   return CycleObject,
             MUIA_Background, MUII_ButtonBack,
             MUIA_Cycle_Entries, cycle_index,
          End;
}
/*=*/

/*=----------------------------- BuildProviderList() -------------------------*
 * Fills the provider cycle gadget's entries. Returns the current provider's  *
 * position.                                                                  *
 *----------------------------------------------------------------------------*/
static int BuildProviderList(void)
{
   const struct Provider *p;
   int i, active = 0;

   for (i = 0; i < MAX_PROVIDERS && (p = GetProviderByIndex(i)); i++)
   {
      cycle_providers[i] = (char *)p->name;

      if (p == GetProvider())
         active = i;
   }
   cycle_providers[i] = NULL;

   return active;
}
/*=*/

/*=----------------------------- UpdateWindowTitle() -------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static void UpdateWindowTitle(void)
{
   static char wintitle[64];

   snprintf(wintitle, sizeof(wintitle), "%s - %s", NAME, GetProvider()->name);
   set(win, MUIA_Window_Title, wintitle);
}
/*=*/

static void SaveLastProvider(void);
static void SaveScale(void);

/*=----------------------------- PresetBox() ---------------------------------*
 * The window size at which provider 'p's page is shown exactly 's' times     *
 * enlarged. Only the page area changes size, so the rest of the window is    *
 * measured as it is now. Returns whether that fits on the screen.            *
 *----------------------------------------------------------------------------*/
static BOOL PresetBox(const struct Provider *p, int s, LONG *ww, LONG *wh)
{
   struct Window *w = _window(render_obj);

   if (!w || !w->WScreen)
      return FALSE;   // Window not open

   *ww = w->Width  - _mwidth(render_obj)  + p->width * s + RENDER_EXTRA_W;
   *wh = w->Height - _mheight(render_obj) + p->height * s;

   // The gadget rows may want the window wider than the page; the page is then centred
   if (*ww < w->MinWidth)  *ww = w->MinWidth;
   if (*wh < w->MinHeight) *wh = w->MinHeight;

   return *ww <= w->WScreen->Width && *wh <= w->WScreen->Height;
}
/*=*/

/*=----------------------------- ApplyPreset() -------------------------------*
 * Resizes the window so that the page is shown at the largest preset up to   *
 * scale_wanted that fits on the screen. Returns the preset used.             *
 *----------------------------------------------------------------------------*/
static int ApplyPreset(void)
{
   const struct Provider *p = GetProvider();
   struct Window *w = _window(render_obj);
   int s = scale_wanted;
   LONG ww, wh, left, top;

   while (s > 1 && !PresetBox(p, s, &ww, &wh))
      s--;

   if (w && (PresetBox(p, s, &ww, &wh) || s == 1))
   {
      // Moved, if needed, so that it stays on the screen
      left = w->LeftEdge;
      top  = w->TopEdge;

      if (left + ww > w->WScreen->Width)  left = w->WScreen->Width - ww;
      if (top + wh > w->WScreen->Height)  top  = w->WScreen->Height - wh;
      if (left < 0) left = 0;
      if (top < 0)  top  = 0;

      // MUI lays the window out again when it gets its new size
      ChangeWindowBox(w, left, top, ww, wh);
   }

   nnset(cyc_scale, MUIA_Cycle_Active, s - 1);
   return s;
}
/*=*/

/*=----------------------------- ShowPageSize() ------------------------------*
 * Shows the page's real size in the scale gadget: a preset when it is one,   *
 * otherwise the last entry, with the percentage.                             *
 *----------------------------------------------------------------------------*/
static void ShowPageSize(void)
{
   IPTR percent = 100;

   get(render_obj, MUIA_Render_Percent, &percent);

   if (percent % 100 == 0 && percent >= 100 && percent <= 100 * RENDER_MAX_SCALE)
      nnset(cyc_scale, MUIA_Cycle_Active, percent / 100 - 1);
   else
   {
      snprintf(scale_custom, sizeof(scale_custom), "%d%%", (int)percent);

      // Via another entry, so that the cycle gadget shows the new text
      nnset(cyc_scale, MUIA_Cycle_Active, 0);
      nnset(cyc_scale, MUIA_Cycle_Active, SCALE_CUSTOM);
   }
}
/*=*/

/*=----------------------------- SwitchProvider() ----------------------------*
 * Makes 'p' the current provider: new index (in its language), new page      *
 * size, and its page 100.                                                    *
 *----------------------------------------------------------------------------*/
static void SwitchProvider(const struct Provider *p)
{
   Object *cyc;

   if (!p || p == GetProvider())
      return;

   SetProvider(p);   // Also frees the old provider's pages

   // Replace the index cycle gadget; its entries can't be changed in place on every MUI version
   DoMethod(grp_index, MUIM_Group_InitChange);
   DoMethod(grp_index, OM_REMMEMBER, cyc_index);
   MUI_DisposeObject(cyc_index);
   cyc_index = NULL;

   if ((cyc = NewIndexCycle()))
   {
      DoMethod(grp_index, OM_ADDMEMBER, cyc);
      DoMethod(cyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CYC_INDEX);
      cyc_index = cyc;
   }
   DoMethod(grp_index, MUIM_Group_ExitChange);

   // New page size: the window keeps its size (unless smaller than the new page at 100%)
   DoMethod(grp_root, MUIM_Group_InitChange);
   SetAttrs(render_obj, MUIA_Render_PageWidth, p->width, MUIA_Render_PageHeight, p->height, TAG_DONE);
   DoMethod(grp_root, MUIM_Group_ExitChange);

   SaveLastProvider();
   UpdateWindowTitle();
   ClearHistory();   // The old provider's pages are no use here
   OpenPageLink(100);
}
/*=*/

/*=----------------------------- ArrowButton() -------------------------------*
 * A button showing one of MUI's built-in images, such as MUII_ArrowLeft.     *
 * Its look follows the user's MUI settings.                                  *
 *----------------------------------------------------------------------------*/
static Object *ArrowButton(ULONG spec)
{
   return ImageObject,
             ImageButtonFrame,
             MUIA_Background, MUII_ImageButtonBack,
             MUIA_Image_Spec, spec,
             MUIA_Image_FreeVert, TRUE,
             MUIA_InputMode, MUIV_InputMode_RelVerify,
          End;
}
/*=*/

/*=----------------------------- opengui() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
BOOL opengui(void)
{
   int active = BuildProviderList();

   app = ApplicationObject,MUIA_Application_Title           , NAME,
                           MUIA_Application_Version         , VERSTAG_MUI,
                           MUIA_Application_Copyright       , COPYRIGHT,
                           MUIA_Application_Author          , AUTHOR,
                           MUIA_Application_Description     , NAME,
                           MUIA_Application_Base            , BASE,
                           MUIA_Application_DiskObject      , svtx_icon,
                           MUIA_Application_HelpFile        , "PROGDIR:SvTX.guide",
                           MUIA_Application_UseCommodities  , TRUE,

                           SubWindow, win = WindowObject,
                              MUIA_Frame,                MUIV_Frame_None,
                              MUIA_Window_Borderless,    FALSE,
                              MUIA_Window_CloseGadget,   TRUE,
                              MUIA_Window_DepthGadget,   TRUE,
                              MUIA_Window_SizeGadget,    TRUE,
                              MUIA_Window_DragBar,       TRUE,
                              MUIA_Window_Title,         NAME,
                              MUIA_Window_ID,            MAKE_ID('S','V','T','X'),
                              MUIA_HelpNode,             "usage-main",   // Help key: the guide at this node (or the gadget's own)

                              WindowContents, grp_root = VGroup,

                                 Child, HGroup, NoFrame,
                                    // A little room between the gadgets and the window border
                                    MUIA_InnerLeft, 4, MUIA_InnerRight, 4, MUIA_InnerTop, 4, MUIA_InnerBottom, 2,

                                    Child, cyc_provider = CycleObject,
                                       MUIA_Background, MUII_ButtonBack,
                                       MUIA_Cycle_Entries, cycle_providers,
                                       MUIA_HelpNode, "usage-providers",
                                       MUIA_Cycle_Active, active,
                                    End,

                                    Child, grp_index = HGroup, NoFrame,
                                       MUIA_Group_Spacing, 0,
                                       MUIA_InnerLeft, 0, MUIA_InnerRight, 0, MUIA_InnerTop, 0, MUIA_InnerBottom, 0,
                                       Child, cyc_index = NewIndexCycle(),
                                    End,

                                    Child, cyc_scale = CycleObject,
                                       MUIA_Background, MUII_ButtonBack,
                                       MUIA_Cycle_Entries, cycle_scales,
                                       MUIA_HelpNode, "usage-scale",
                                       MUIA_Weight, 0,
                                    End,
                                    Child, HVSpace,

                                    Child, grp_sub = HGroup, NoFrame,
                                       MUIA_HelpNode, "usage-subpages",
                                       //MUIA_Disabled, TRUE,

                                       Child, but_subprev = ArrowButton(MUII_ArrowLeft),

                                       Child, txt_sub = TextObject,
                                          MUIA_Weight, 1,
                                          MUIA_Text_PreParse, "\33c",
                                          MUIA_Text_Contents, "-",
                                          MUIA_Text_SetMin, FALSE,
                                       End,

                                       Child, but_subnext = ArrowButton(MUII_ArrowRight),
                                    End,

                                    Child, grp_status = HGroup, NoFrame,

                                       Child, HVSpace,

                                       Child, but_prev = ArrowButton(MUII_ArrowLeft),

                                       Child, str_page = StringObject,
                                          StringFrame,
                                          MUIA_Weight, 1,
                                          MUIA_String_MaxLen, 4,
                                          MUIA_String_Accept, (IPTR)"0123456789", 
                                          MUIA_String_Contents, "100",
                                          MUIA_InputMode,  MUIV_InputMode_RelVerify,
                                       End,

                                       Child, but_next = ArrowButton(MUII_ArrowRight),
                                    End,
                                 End,

                                 Child, render_obj = NewObject(render_mcc->mcc_Class, NULL, NoFrame, MUIA_Render_PageWidth, GetProvider()->width, MUIA_Render_PageHeight, GetProvider()->height, MUIA_Render_Scale, scale_wanted, MUIA_InnerLeft, 0, MUIA_InnerRight, 0, MUIA_InnerTop, 0, MUIA_InnerBottom, 0, MUIA_Background, MUII_WindowBack, TAG_DONE),

                                 Child, gau_info = GaugeObject,
                                    GaugeFrame,
                                    MUIA_Gauge_Max, 100,
                                    MUIA_Gauge_Current, 0,
                                    MUIA_Gauge_InfoText, GetString(STR_WELCOME),
                                    MUIA_Gauge_Horiz, TRUE,
                                 End,

                              End,
                           End,
                        End;

   if (!app)
   {
      puts("Could not create application!\n");
      return FALSE;
   }

   DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
   DoMethod(but_prev, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_BUT_PREV);
   DoMethod(but_next, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_BUT_NEXT);
   DoMethod(str_page, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_STR_PAGE);
   DoMethod(cyc_index, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CYC_INDEX);
   DoMethod(but_subprev, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_BUT_SUBPREV);
   DoMethod(but_subnext, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_BUT_SUBNEXT);
   DoMethod(cyc_provider, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CYC_PROVIDER);
   DoMethod(cyc_scale, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_CYC_SCALE);
   DoMethod(render_obj, MUIM_Notify, MUIA_Render_Percent, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_RENDER_SIZE);

   // A new window gets the last preset's size; after that MUI remembers its size (MUIA_Window_ID)
   UpdateWindowTitle();
   set(win, MUIA_Window_Open, TRUE);

   OpenPageLink(100);
   return TRUE;
}
/*=*/


/*=----------------------------- handler() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void handler(void)
{
   BOOL going   = TRUE;
   ULONG muisig = 0;
   APTR temps;
   unsigned int page = 100, cycpos = 0;

   while (going)
   {
      switch (DoMethod(app, MUIM_Application_NewInput, &muisig))
      {
         case MUIV_Application_ReturnID_Quit :
            going = FALSE;
            break;

         case ID_BUT_PREV :
         {
            get(str_page, MUIA_String_Contents, &temps);
            page = atoi(temps);

            if (page >= 101)
            {
               page -= 1;
               OpenPageLink(page);
            }
         }  break;

         case ID_BUT_NEXT :
         {
            get(str_page, MUIA_String_Contents, &temps);
            page = atoi(temps);

            if (page < 899)
            {
               OpenPageLink(page+1);
            }
         }  break;

         case ID_STR_PAGE :
         {
            get(str_page, MUIA_String_Contents, &temps);
            page = atoi(temps);

            if (page >= 100)
            {
               OpenPageLink(page);
            }
         }  break;

         case ID_BUT_SUBPREV :
         {
            if (GetCurrentSubPage() > 0)
               ShowSubPage(GetCurrentSubPage() - 1);
         }  break;

         case ID_BUT_SUBNEXT :
         {
            int cur = GetCurrentSubPage();

            if (cur < 0)
               break;

            if (cur + 1 < GetSubPageCount())
               ShowSubPage(cur + 1);
            else if (HasMoreSubPages())
            {
               SetGaugeStatus(GetString(STR_OPENING_SUB));
               set(grp_status, MUIA_Disabled, TRUE);

               // On failure the provider has set the status text
               if (LoadMoreSubPages())
                  ShowSubPage(cur + 1);

               set(grp_status, MUIA_Disabled, FALSE);
            }
         }  break;

         case ID_CYC_INDEX :
         {
            if (!cyc_index)
               break;

            get(cyc_index, MUIA_Cycle_Active, &temps);
            cycpos = (unsigned int)temps;
            set(cyc_index, MUIA_Disabled, TRUE);

            if (cycpos > 0 && cycpos <= MAX_INDEX && cycle_index[cycpos])
            {
               page = GetProvider()->index[cycpos - 1].page;
               OpenPageLink(page);
               set(cyc_index, MUIA_Cycle_Active, 0);
            }

            set(cyc_index, MUIA_Disabled, FALSE);

         }  break;
         case ID_CYC_PROVIDER :
         {
            get(cyc_provider, MUIA_Cycle_Active, &temps);

            set(cyc_provider, MUIA_Disabled, TRUE);
            SwitchProvider(GetProviderByIndex((int)(IPTR)temps));
            set(cyc_provider, MUIA_Disabled, FALSE);
         }  break;

         case ID_CYC_SCALE :
         {
            get(cyc_scale, MUIA_Cycle_Active, &temps);

            if ((int)(IPTR)temps >= SCALE_CUSTOM)
            {
               ShowPageSize();   // The current size: nothing to do
               break;
            }

            // A preset too large for the screen isn't kept
            scale_wanted = (int)(IPTR)temps + 1;
            scale_wanted = ApplyPreset();
            SaveScale();
         }  break;

         case ID_RENDER_SIZE :
            ShowPageSize();
            break;

         default:
            break;
      }

      if (going && muisig)
         Wait(muisig);
   }
}
/*=*/


/*=----------------------------- LoadLastProvider() --------------------------*
 * Selects the provider and scale used last time, kept in the environment     *
 * variables PROVIDER_VAR and SCALE_VAR (ENV:, copied from ENVARC: at boot).  *
 * Unset or unknown: the defaults stay.                                       *
 *----------------------------------------------------------------------------*/
static void LoadLastProvider(void)
{
   char id[32];
   const struct Provider *p;

   if (GetVar(PROVIDER_VAR, id, sizeof(id), GVF_GLOBAL_ONLY) > 0 && (p = FindProvider(id)))
      SetProvider(p);

   // The scale, too
   if (GetVar(SCALE_VAR, id, sizeof(id), GVF_GLOBAL_ONLY) > 0 && id[0] >= '1' && id[0] <= '0' + RENDER_MAX_SCALE)
      scale_wanted = id[0] - '0';
}
/*=*/

/*=----------------------------- SaveLastProvider() --------------------------*
 * Remembers the current provider for the next start, in ENV: and ENVARC:.    *
 *----------------------------------------------------------------------------*/
static void SaveLastProvider(void)
{
   const char *id = GetProvider()->id;

   SetVar(PROVIDER_VAR, (STRPTR)id, strlen(id), GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
}
/*=*/

/*=----------------------------- SaveScale() ---------------------------------*
 * Remembers scale_wanted for the next start, in ENV: and ENVARC:.            *
 *----------------------------------------------------------------------------*/
static void SaveScale(void)
{
   char val[2] = { (char)('0' + scale_wanted), 0 };

   SetVar(SCALE_VAR, val, 1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
}
/*=*/

/*=----------------------------- ReadArguments() -----------------------------*
 * PROVIDER=<id> selects the Teletext service for this run (default: the      *
 * last one chosen in the window, else SVT), see the ids in urlparser.c.      *
 * Only when started from the shell.                                          *
 *----------------------------------------------------------------------------*/
BOOL ReadArguments(void)
{
   struct RDArgs *rda;
   LONG args[1] = { 0 };
   const struct Provider *p;
   BOOL ok = TRUE;

   if (!(rda = ReadArgs("PROVIDER/K", args, NULL)))
   {
      PrintFault(IoErr(), NAME);
      return FALSE;
   }

   if (args[0])
   {
      if ((p = FindProvider((char *)args[0])))
         SetProvider(p);
      else
      {
         int i;

         Printf("%s: unknown provider '%s', use one of:", NAME, args[0]);
         for (i = 0; (p = GetProviderByIndex(i)); i++)
            Printf(" %s", p->id);
         Printf("\n");
         ok = FALSE;
      }
   }

   FreeArgs(rda);
   return ok;
}
/*=*/

/*=----------------------------- main() --------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int main(int argc, char **argv)
{
   if (init())
   {
      LoadLastProvider();   // Before ReadArguments(), so that PROVIDER= wins

      if ((argc == 0 || ReadArguments()) && opengui())   // argc 0: started from Workbench
         handler();
   }

   cleanup();
   return 0;
}
/*=*/
