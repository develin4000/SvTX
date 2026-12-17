/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.1                           =<-
->= File     : rendermcc.c                   =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-12-17                    =<-
->============================================<-
*/

#ifndef __RENDERMCC_H__
#define __RENDERMCC_H__

struct Picture
{
   WORD width;
   WORD height;
   WORD depth;
   struct BitMap *bmap;
};

struct RenderData
{
   BOOL   active;
   UBYTE  *imgdata;
   LONG   imgsize;
   LONG   img_w;          // Size of the picture in imgdata, in pixels
   LONG   img_h;
   LONG   page_w;         // Size of the page area (MUIA_Render_PageWidth/Height)
   LONG   page_h;
   LONG   scale;          // MUIA_Render_Scale: default size, 1..RENDER_MAX_SCALE
   UBYTE  *scaled;        // imgdata scaled to scaled_w x scaled_h, made when drawn
   LONG   scaled_size;    // Size of the scaled buffer in bytes
   LONG   scaled_w;
   LONG   scaled_h;
   BOOL   scaled_valid;   // scaled holds the current imgdata at scaled_w x scaled_h
   LONG   draw_x;         // Where the picture is drawn, relative to the page area
   LONG   draw_y;
   LONG   draw_w;         // ...and its size there
   LONG   draw_h;
   LONG   percent;        // MUIA_Render_Percent: the page's size in % of 100%
   LONG   percent_told;   // The last percent notified
   LONG   decode_size; 
   UBYTE  *decdata;

   struct Picture *picdata;
   struct Screen *screen;
};

#define SERIALNUMBER        (1)
#define TAGBASE_DEVELIN     (TAG_USER | (SERIALNUMBER<<16))
#define MUIM_TriggerRedraw  (TAGBASE_DEVELIN | 0x0001)
#define MUIM_DecodeImage    (TAGBASE_DEVELIN | 0x0002)
#define MUIM_SetDecdata     (TAGBASE_DEVELIN | 0x0003)
#define MUIM_SetDecsize     (TAGBASE_DEVELIN | 0x0004)
#define MUIM_SetPixels      (TAGBASE_DEVELIN | 0x0005)

/* Size of the page at 100% in pixels (default 520 x 400), settable; see
   Render_Set(). */
#define MUIA_Render_PageWidth   (TAGBASE_DEVELIN | 0x0101)
#define MUIA_Render_PageHeight  (TAGBASE_DEVELIN | 0x0102)

/* The page area can be resized freely: the page is drawn as large as fits,
   with its aspect ratio kept, centred on black. Links are still given in
   the picture's own pixels.

   MUIA_Render_Scale (1..RENDER_MAX_SCALE, init/set) gives the default size
   (100%, 200% or 300%); MUIA_Render_Percent (get, notifies) is the size the
   page is drawn at, in percent. */
#define MUIA_Render_Scale       (TAGBASE_DEVELIN | 0x0103)
#define MUIA_Render_Percent     (TAGBASE_DEVELIN | 0x0104)
#define RENDER_MAX_SCALE    3

#define RENDER_DEFAULT_W    520
#define RENDER_DEFAULT_H    400
#define RENDER_EXTRA_W      12     // Extra black margin to the right of the page

/* MUIM_SetPixels: shows ready-made ARGB pixels (width*4 bytes per row),
   bypassing datatypes. They are copied; NULL clears the view. */
struct MUIP_SetPixels
{
   ULONG MethodID;
   UBYTE *pixels;
   LONG  width;
   LONG  height;
};


// Prototypes...
void Cleanup_Render(struct MUI_CustomClass *);
struct MUI_CustomClass *Init_Render(void);


// Global variable...
static struct MUI_CustomClass *render_mcc = NULL;
ULONG render_left, render_top;

#endif // __RENDERMCC_H__
