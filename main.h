/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : main.c                        =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-
*/

#ifndef __MAIN_H__
#define __MAIN_H__

/* Standard... */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* System... */
#include <clib/alib_protos.h>
#include <dos/dos.h>
#include <exec/libraries.h>
#include <utility/tagitem.h>
#include <libraries/iffparse.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/icon.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <libraries/mui.h>
#include <proto/multimedia.h>

#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <proto/datatypes.h>

#define JSMN_HEADER
#include "jsmn.h"

#include "rendermcc.h"
#include "base64.h"
#include "lang.h"
#include "provider.h"
#include "urlparser.h"


/*=----------------------------- Patches and Macros()-------------------------*
 * Patching some incompatible functions and adds some useful macros           *
 *----------------------------------------------------------------------------*/

/* Compiler specific stuff */

#ifdef __MORPHOS__

#define REG(x)

#ifndef DISPATCHER
#define DISPATCHER(Name) \
static ULONG Name##_Dispatcher(void); \
struct EmulLibEntry GATE ##Name##_Dispatcher = { TRAP_LIB, 0, (void (*)(void)) Name##_Dispatcher }; \
static ULONG Name##_Dispatcher(void) { struct IClass *cl=(struct IClass*)REG_A0; Msg msg=(Msg)REG_A1; Object *obj=(Object*)REG_A2;
#define DISPATCHER_REF(Name) &GATE##Name##_Dispatcher
#define DISPATCHER_END }
#endif

#else

#define REG(x) register __ ## x

#define DISPATCHER(Name) ULONG ASM SAVEDS Name##Dispatcher(REG(a0) struct IClass *cl,REG(a2),REG(a1) Msg msg)
#define DISPATCHER_REF(Name) Name##Dispatcher
#define DISPATCHER_END

#endif

/*=*/

#define VYEARS    "2022"
#define AUTHOR    "Stefan Blixth"
#define EMAIL     "stefan@onyxsoft.se"
#define URL       "www.onyxsoft.se"
#define COMPANY   "OnyxSoft"
#define COPYRIGHT "(c) " VYEARS " " AUTHOR ", " COMPANY

#define VERSION   "1"
#define REVISION  "0"

#ifndef __AMIGADATE__
 #define __AMIGADATE__   "16.06.22"
#endif

#define DATE            __AMIGADATE__

#define NAME            "SvTX"
#define VERS            "SvTX "VERSION"."REVISION
#define BASE            "SVTX"
#define PROVIDER_VAR    "SvTX.provider"   // ENV: variable holding the last provider's id
#define SCALE_VAR       "SvTX.scale"      // ENV: variable holding the last scale (1-3)

#if defined (__MORPHOS__)
   #define VERSSHORT       VERSION"."REVISION" [MorphOS, PowerPC]"
#elif defined (__AROS__)
   #define VERSSHORT       VERSION"."REVISION" [AROS, x86]"
#elif defined (__amigaos4__)
   #define VERSSHORT       VERSION"."REVISION" [AmigaOS, PowerPC]"
#else
   #define VERSSHORT       VERSION"."REVISION" [AmigaOS, 68k]"
#endif


#define VSTRING         VERS" ("DATE") � "VYEARS " " AUTHOR ", " COMPANY
#define VERSTAG         "$VER:" VSTRING
#define VERSTAG_MUI     "$VER: "VERS " ("DATE")"
#define VERSTAG_SCREEN  VERS " ("DATE") "
#define ABOUT           "SvTX is a little Teletext viewer for several European Teletext services.\n\nAuthor : "AUTHOR " ("EMAIL")\nVersion : "VERSSHORT"\n\n\33c"URL"\n\n\33c�Copyright "VYEARS " " COMPANY


static const char version[] = VERSTAG;

#ifndef MAKE_ID
 #define MAKE_ID(a,b,c,d) ((ULONG) (a)<<24 | (ULONG) (b)<<16 | (ULONG) (c)<<8 | (ULONG) (d))
#endif


/* Global variables... */
static Object *app        = NULL;  // MUI-Application object
static Object *win        = NULL;  // MUI-Window object
static Object *gau_info   = NULL;  // Info-Gauge
static Object *render_obj = NULL;  // Render object
static Object *cyc_index  = NULL;  // Cycle-gadget (index of the provider)
static Object *grp_index  = NULL;  // Group holding cyc_index, which is replaced on a provider change
static Object *cyc_provider = NULL; // Cycle-gadget (provider)
static Object *grp_root   = NULL;  // The window's contents
static Object *cyc_scale  = NULL;  // Cycle-gadget (100%, 200%, 300%, current size)
static Object *but_prev   = NULL;  // Button
static Object *but_next   = NULL;  // Button
static Object *str_page   = NULL;  // String
static Object *grp_status = NULL;  // Group object
static Object *grp_sub     = NULL; // Sub-page group
static Object *but_subprev = NULL; // Button
static Object *but_subnext = NULL; // Button
static Object *txt_sub     = NULL; // Sub-page "n/m" text

// Enumerated Objects...
enum
{
   ID_MENU_ABOUT = 1,
   ID_MENU_ICONIFY,
   ID_MENU_QUIT,
   ID_MENU_SNAPSHOT,
   ID_MENU_UNSNAPSHOT,
   ID_MENU_PREFERENCES,
   ID_MENU_MUISETTINGS,
   ID_STR_PAGE,
   ID_BUT_PREV,
   ID_BUT_NEXT,
   ID_CYC_INDEX,
   ID_BUT_SUBPREV,
   ID_BUT_SUBNEXT,
   ID_CYC_PROVIDER,
   ID_CYC_SCALE,
   ID_RENDER_SIZE,
};


#define MAX_INDEX 31

/* Cycle gadget: a title followed by the current provider's index */
static char *cycle_index[MAX_INDEX + 2];
static char cycle_title[48];
static char cycle_labels[MAX_INDEX][48];

/* Cycle gadget: the size presets (entry n is n+1 times), and last the size
   the page really has when the user has resized the window ("240%") */
#define SCALE_CUSTOM  RENDER_MAX_SCALE
static char scale_custom[8] = "-";
static char *cycle_scales[] = { "100%", "200%", "300%", scale_custom, NULL };
static int scale_wanted = 1;   // Last preset chosen by the user, 1..RENDER_MAX_SCALE

/* Cycle gadget: the providers */
#define MAX_PROVIDERS 31
static char *cycle_providers[MAX_PROVIDERS + 1];



// Prototypes...
void OpenPageLink(WORD);
void HistoryBack(void);
void ShowSubPage(int);
void SetGaugeStatus(const char *);

#endif // __MAIN_H__
