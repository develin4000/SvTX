/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : rendermcc.c                   =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-
*/

#include "main.h"
#include <devices/rawkeycodes.h>   // RAWKEY_NM_BUTTON_FOURTH: the mouse's back side button

#define BACK_BOUNCE_MS  300        // Releases of the back button closer than this are one press

/*=----------------------------- Render_New() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_New(struct IClass *cl, Object *obj, struct opSet *msg)
{
   struct RenderData *data;

   obj = DoSuperNew(cl, obj,
         InnerSpacing(0, 0),
         MUIA_Frame,        MUIV_Frame_None,
         MUIA_Background,   MUII_WindowBack,
         MUIA_FillArea,     TRUE,
         MUIA_DoubleBuffer, TRUE,
         TAG_MORE,          msg->ops_AttrList);

   if (!obj)
   {
      return(0);
   }

   data = (struct RenderData *)INST_DATA(cl, obj);

   data->active      = FALSE;
   data->imgdata     = NULL; // Imageptr after decoding
   data->imgsize     = 0;    // Size of the decoded image data
   data->screen      = NULL;
   data->picdata     = NULL;
   data->decode_size = 0; 
   data->decdata     = NULL;
   data->img_w       = 0;
   data->img_h       = 0;
   data->page_w      = GetTagData(MUIA_Render_PageWidth,  RENDER_DEFAULT_W, msg->ops_AttrList);
   data->page_h      = GetTagData(MUIA_Render_PageHeight, RENDER_DEFAULT_H, msg->ops_AttrList);
   data->scale       = GetTagData(MUIA_Render_Scale, 1, msg->ops_AttrList);
   data->scaled      = NULL;
   data->scaled_size = 0;
   data->scaled_valid = FALSE;
   data->scaled_w    = 0;
   data->scaled_h    = 0;
   data->draw_x      = 0;
   data->draw_y      = 0;
   data->draw_w      = 1;
   data->draw_h      = 1;
   data->percent     = 100;
   data->percent_told = 0;

   if (data->scale < 1 || data->scale > RENDER_MAX_SCALE)
      data->scale = 1;

   return((ULONG)obj);
}
/*=*/

/*=----------------------------- Render_Dispose() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Dispose(struct IClass *cl, Object *obj, Msg msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   // data->decdata is owned by urlparser.c (FreeSubPages()), don't free it here

   if (data->imgdata)
      FreeVec(data->imgdata);

   if (data->picdata)
      FreeVec(data->picdata);

   if (data->scaled)
      FreeVec(data->scaled);

   return(DoSuperMethodA(cl, obj, msg));
}
/*=*/

/*=----------------------------- Render_Set() --------------------------------*
 * MUIA_Render_PageWidth/Height/Scale. A new size takes effect at the next    *
 * layout: when the window is open, do the set between MUIM_Group_InitChange  *
 * and MUIM_Group_ExitChange on a parent group. A new page size drops the     *
 * picture shown. MUIA_Render_Percent is only set by the class itself, to     *
 * notify about a new size.                                                   *
 *----------------------------------------------------------------------------*/
static ULONG Render_Set(struct IClass *cl, Object *obj, struct opSet *msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);
   struct TagItem *tags = msg->ops_AttrList, *tag;

   while ((tag = NextTagItem(&tags)))
   {
      switch (tag->ti_Tag)
      {
         case MUIA_Render_PageWidth:
            if ((LONG)tag->ti_Data > 0 && (LONG)tag->ti_Data != data->page_w)
            {
               data->page_w = tag->ti_Data;
               data->active = FALSE;
            }
            break;

         case MUIA_Render_PageHeight:
            if ((LONG)tag->ti_Data > 0 && (LONG)tag->ti_Data != data->page_h)
            {
               data->page_h = tag->ti_Data;
               data->active = FALSE;
            }
            break;

         case MUIA_Render_Scale:
            if ((LONG)tag->ti_Data >= 1 && (LONG)tag->ti_Data <= RENDER_MAX_SCALE)
               data->scale = tag->ti_Data;
            break;
      }
   }

   return DoSuperMethodA(cl, obj, (Msg)msg);
}
/*=*/

/*=----------------------------- Render_Get() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Get(struct IClass *cl, Object *obj, struct opGet *msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   switch (msg->opg_AttrID)
   {
      case MUIA_Render_Percent:
         *msg->opg_Storage = data->percent;
         return TRUE;
   }

   return DoSuperMethodA(cl, obj, (Msg)msg);
}
/*=*/

/*=----------------------------- Render_Setup() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Setup(struct IClass *cl, Object *obj, Msg msg)
{
   if (!DoSuperMethodA(cl, obj, msg))
      return(FALSE);

   MUI_RequestIDCMP(obj, IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY);
   return(TRUE);
}
/*=*/


/*=----------------------------- Render_Cleanup() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Cleanup(struct IClass *cl, Object *obj, Msg msg)
{
   MUI_RejectIDCMP(obj, IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY);
   return(DoSuperMethodA(cl, obj, (Msg)msg));
}
/*=*/

/*=----------------------------- Render_Askminmax() --------------------------*
 * The page area can grow freely; it can't be smaller than the page at 100%.  *
 * Its default size is the page at MUIA_Render_Scale (the size of a new       *
 * window; MUI remembers the size the user gives it).                         *
 *----------------------------------------------------------------------------*/
static ULONG Render_Askminmax(struct IClass *cl, Object *obj, struct MUIP_AskMinMax *msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   DoSuperMethodA(cl, obj, (Msg)msg);

   // RENDER_EXTRA_W pixels extra to get the image data aligned correct in the window =)
   msg->MinMaxInfo->MinWidth  += data->page_w + RENDER_EXTRA_W;
   msg->MinMaxInfo->MinHeight += data->page_h;
   msg->MinMaxInfo->DefWidth  += data->page_w * data->scale + RENDER_EXTRA_W;
   msg->MinMaxInfo->DefHeight += data->page_h * data->scale;
   msg->MinMaxInfo->MaxWidth   = MUI_MAXMAX;
   msg->MinMaxInfo->MaxHeight  = MUI_MAXMAX;

   return(0);
}
/*=*/

/*=----------------------------- FitPage() -----------------------------------*
 * Works out where the picture goes in an area of aw x ah pixels: the page    *
 * as large as fits, with its aspect ratio kept, centred. The scale factor is *
 * num/den. Sets draw_x/y (relative to the area), draw_w/h and percent.       *
 *----------------------------------------------------------------------------*/
static void FitPage(struct RenderData *data, LONG aw, LONG ah)
{
   LONG num, den, iw, ih;

   if (aw < 1) aw = 1;
   if (ah < 1) ah = 1;

   // Width or height limited, whichever gives the smaller page
   if (aw * data->page_h <= ah * data->page_w)
   {
      num = aw;
      den = data->page_w;
   }
   else
   {
      num = ah;
      den = data->page_h;
   }

   data->percent = num * 100 / den;

   // The picture is normally exactly the page size, but needn't be
   iw = (data->active && data->img_w > 0) ? data->img_w : data->page_w;
   ih = (data->active && data->img_h > 0) ? data->img_h : data->page_h;

   data->draw_w = iw * num / den;
   data->draw_h = ih * num / den;

   if (data->draw_w < 1) data->draw_w = 1;
   if (data->draw_h < 1) data->draw_h = 1;

   data->draw_x = (aw - data->draw_w) / 2;
   data->draw_y = (ah - data->draw_h) / 2;

   if (data->draw_x < 0) data->draw_x = 0;
   if (data->draw_y < 0) data->draw_y = 0;
}
/*=*/

/*=----------------------------- Lerp() --------------------------------------*
 * Mixes two ARGB pixels: t = 0 gives a, t = 256 gives b. Two channels are    *
 * done at a time, 16 bits each.                                              *
 *----------------------------------------------------------------------------*/
static inline ULONG Lerp(ULONG a, ULONG b, ULONG t)
{
   ULONG u = 256 - t;
   ULONG rb = ((((a & 0x00FF00FF) * u) + ((b & 0x00FF00FF) * t)) >> 8) & 0x00FF00FF;
   ULONG ag = ((((a >> 8) & 0x00FF00FF) * u) + (((b >> 8) & 0x00FF00FF) * t)) & 0xFF00FF00;

   return rb | ag;
}
/*=*/

/*=----------------------------- CoverAxis() ---------------------------------*
 * For each of the 'dn' output pixels along one axis: the two source pixels   *
 * to mix (p0, p1) and the share of p1 (0-256), which is how much of the      *
 * output pixel lies on p1. Only an output pixel straddling the border of two *
 * source pixels is mixed, so edges stay sharp at any size.                   *
 *----------------------------------------------------------------------------*/
static void CoverAxis(LONG sn, LONG dn, LONG *p0, LONG *p1, UWORD *t)
{
   LONG i, b;
   long long share;

   for (i = 0; i < dn; i++)
   {
      // The source border nearest to the centre of output pixel i, (i + 0.5) * sn / dn
      b = (LONG)(((long long)(2 * i + 1) * sn + dn) / (2 * dn));

      // Share of the output pixel (i .. i+1) * sn / dn right of the border, exactly
      share = 256 * ((long long)(i + 1) * sn - (long long)b * dn) / sn;

      if (share < 0)   share = 0;
      if (share > 256) share = 256;

      p0[i] = b - 1 < 0 ? 0 : (b - 1 > sn - 1 ? sn - 1 : b - 1);
      p1[i] = b > sn - 1 ? sn - 1 : b;
      t[i]  = (UWORD)share;
   }
}
/*=*/

/*=----------------------------- MakeScaled() --------------------------------*
 * Fills data->scaled with imgdata scaled to dw x dh. A whole factor (2x, 3x) *
 * copies pixels and stays perfectly sharp; other sizes mix only the pixels   *
 * on borders (see CoverAxis()). Returns FALSE if there is no memory for it.  *
 *----------------------------------------------------------------------------*/
static BOOL MakeScaled(struct RenderData *data, LONG dw, LONG dh)
{
   LONG w = data->img_w, h = data->img_h, size = dw * dh * 4;
   const ULONG *img = (const ULONG *)data->imgdata;
   ULONG *dst;
   LONG x, y, i, k;

   if (data->scaled_valid && data->scaled_w == dw && data->scaled_h == dh)
      return TRUE;

   data->scaled_valid = FALSE;

   if (!data->scaled || data->scaled_size != size)
   {
      if (data->scaled)
         FreeVec(data->scaled);

      data->scaled_size = 0;

      if (!(data->scaled = AllocVec(size, MEMF_ANY)))
         return FALSE;

      data->scaled_size = size;
   }

   k = dw / w < dh / h ? dw / w : dh / h;
   if (k < 1)
      k = 1;

   if (dw == w * k && dh == h * k)
   {
      // Whole factor: every pixel becomes a k x k block
      for (y = 0; y < h; y++)
      {
         dst = (ULONG *)data->scaled + y * k * dw;

         for (x = 0; x < w; x++)
            for (i = 0; i < k; i++)
               *dst++ = img[y * w + x];

         // The other k-1 rows of the block are copies of this one
         for (i = 1; i < k; i++)
            CopyMem((ULONG *)data->scaled + y * k * dw, (ULONG *)data->scaled + (y * k + i) * dw, dw * 4);
      }
   }
   else
   {
      LONG *xp0, *xp1, *yp0, *yp1;
      UWORD *xt, *yt;
      APTR tables;

      if (!(tables = AllocVec((dw + dh) * (2 * sizeof(LONG) + sizeof(UWORD)), MEMF_ANY)))
         return FALSE;

      xp0 = (LONG *)tables;
      xp1 = xp0 + dw;
      yp0 = xp1 + dw;
      yp1 = yp0 + dh;
      xt  = (UWORD *)(yp1 + dh);
      yt  = xt + dw;

      CoverAxis(w, dw, xp0, xp1, xt);
      CoverAxis(h, dh, yp0, yp1, yt);

      dst = (ULONG *)data->scaled;

      for (y = 0; y < dh; y++)
      {
         const ULONG *r0 = img + yp0[y] * w, *r1 = img + yp1[y] * w;
         ULONG ty = yt[y];

         for (x = 0; x < dw; x++)
         {
            ULONG top = Lerp(r0[xp0[x]], r0[xp1[x]], xt[x]);
            ULONG bot = Lerp(r1[xp0[x]], r1[xp1[x]], xt[x]);

            *dst++ = Lerp(top, bot, ty);
         }
      }

      FreeVec(tables);
   }

   data->scaled_w     = dw;
   data->scaled_h     = dh;
   data->scaled_valid = TRUE;
   return TRUE;
}
/*=*/

/*=----------------------------- Render_Draw() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Draw(struct IClass *cl, Object *obj, struct MUIP_Draw *msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);
   struct RastPort *rp = _rp(obj);

   render_left = _mleft(obj);
   render_top  = _mtop(obj);

   DoSuperMethodA(cl, obj, (Msg)msg);

   if ((msg->flags & MADF_DRAWUPDATE)) // Triggered draw update from function
   {
      return(0);
   }
   else if (msg->flags & MADF_DRAWOBJECT)
   {
      FillPixelArray(rp, render_left, render_top, _mwidth(obj), _mheight(obj), 0x00000000);

      FitPage(data, _mwidth(obj), _mheight(obj));

      // Tell the application about a new size, but not from inside the drawing
      if (data->percent != data->percent_told)
      {
         data->percent_told = data->percent;
         DoMethod(_app(obj), MUIM_Application_PushMethod, obj, 3, MUIM_Set, MUIA_Render_Percent, data->percent);
      }

      if (data->active && data->imgdata)
      {
         UBYTE *pixels = data->imgdata;
         LONG w = data->img_w, h = data->img_h;

         if ((data->draw_w != w || data->draw_h != h) && MakeScaled(data, data->draw_w, data->draw_h))
         {
            pixels = data->scaled;
            w = data->draw_w;
            h = data->draw_h;
         }

         // Out of memory for the scaled picture: it is drawn at 100% instead
         if (w > _mwidth(obj) - data->draw_x)  w = _mwidth(obj) - data->draw_x;
         if (h > _mheight(obj) - data->draw_y) h = _mheight(obj) - data->draw_y;

         if (w > 0 && h > 0)
            WritePixelArray(pixels, 0, 0, (pixels == data->scaled ? data->draw_w : data->img_w) * 4, rp, render_left + data->draw_x, render_top + data->draw_y, w, h, RECTFMT_ARGB);
      }
   }

   return(0);
}
/*=*/

/*=----------------------------- Render_Show ---------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Show(struct IClass *cl, Object *obj, Msg msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   data->screen = _screen(obj);
   return(DoSuperMethodA(cl, obj, (Msg)msg));
}
/*=*/

/*=----------------------------- Render_Event() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Input(struct IClass *cl, Object *obj, struct MUIP_HandleInput *msg)
{
   #define _between(a,x,b) ((x)>=(a) && (x)<=(b))
   #define _isinobject(x,y) (_between(_mleft(obj),(x),_mright(obj)) && _between(_mtop(obj),(y),_mbottom(obj)))
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);
   LONG mx, my;
   WORD pos;

   if (msg->imsg)
   {
      switch (msg->imsg->Class)
      {
         case IDCMP_MOUSEBUTTONS:
         {
            if (msg->imsg->Code == SELECTDOWN && data->active)
            {
               if (_isinobject(msg->imsg->MouseX, msg->imsg->MouseY))
               {
                  // Back to the picture's own pixels, which the links are given in
                  mx = msg->imsg->MouseX - (LONG)render_left - data->draw_x;
                  my = msg->imsg->MouseY - (LONG)render_top  - data->draw_y;

                  if (_between(0, mx, data->draw_w - 1) && _between(0, my, data->draw_h - 1))
                  {
                     mx = mx * data->img_w / data->draw_w;
                     my = my * data->img_h / data->draw_h;

                     if ((pos = FindSubPageLink(mx, my)))
                        OpenPageLink(pos);
                  }
               }
            }
         } break;

         case IDCMP_RAWKEY:
         {
            // The mouse's back side button comes as a key; go back when it is released
            if (msg->imsg->Code == (RAWKEY_NM_BUTTON_FOURTH | IECODE_UP_PREFIX))
            {
               static ULONG last_secs = 0, last_micros = 0;
               ULONG secs = msg->imsg->Seconds, micros = msg->imsg->Micros;

               // A button that bounces sends more than one release for one press:
               // only the first within BACK_BOUNCE_MS counts (by when they happened,
               // so also when they have waited while a page was loading)
               if ((last_secs == 0 && last_micros == 0) ||
                   secs > last_secs + 1 ||
                   (secs - last_secs) * 1000000 + micros - last_micros >= BACK_BOUNCE_MS * 1000)
               {
                  last_secs   = secs;
                  last_micros = micros;
                  HistoryBack();
               }
            }
         } break;
      }
   }

   return(DoSuperMethodA(cl, obj, (Msg)msg));
}
/*=*/

/*=----------------------------- Render_Trigger() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Trigger(struct IClass *cl, Object *obj)
{
   MUI_Redraw(obj, MADF_DRAWUPDATE);
   return (TRUE);
}
/*=*/

/*=----------------------------- Render_Decode() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Decode(struct IClass *cl, Object *obj)
{
   Object *dtobj = NULL;
   struct BitMapHeader *bmhead = NULL;
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   // Nothing is shown until a new image has been decoded successfully
   data->active = FALSE;
   data->scaled_valid = FALSE;

   if (!data->decdata || !data->decode_size)
      return 0;

   dtobj = NewDTObject(NULL,
                       DTA_SourceType,        DTST_MEMORY,
                       DTA_SourceAddress,     data->decdata,
                       DTA_SourceSize,        data->decode_size,
                       DTA_GroupID,           GID_PICTURE,
                       PDTA_FreeSourceBitMap, TRUE,
                       PDTA_Screen,           data->screen,
                       PDTA_DestMode,         PMODE_V43,
                       TAG_DONE);

   if(!dtobj)
      return 0;

   if( GetDTAttrs(dtobj, PDTA_BitMapHeader, &bmhead, TAG_DONE) == 0 )
   {
      DisposeDTObject(dtobj);
      return 0;
   }

   if (data->picdata)
   {
      FreeVec(data->picdata);
      data->picdata = NULL;
   }

   if (!(data->picdata = AllocVec(sizeof(struct Picture), MEMF_ANY)))
   {
      DisposeDTObject(dtobj);
      return 0;
   }

   data->picdata->width  = bmhead->bmh_Width;
   data->picdata->height = bmhead->bmh_Height;
   data->picdata->depth  = bmhead->bmh_Depth;

   data->picdata->bmap = AllocBitMap(bmhead->bmh_Width, bmhead->bmh_Height, 8, BMF_MINPLANES|BMF_DISPLAYABLE, NULL);

   if(!data->picdata->bmap)
   {
      DisposeDTObject(dtobj);
      return 0;
   }

   if (data->imgdata)
   {
      FreeVec(data->imgdata);
      data->imgdata = NULL;
   }

   data->imgsize = 0;
   data->imgdata = AllocVec(data->picdata->width*data->picdata->height*4, MEMF_CLEAR);

   if(!data->imgdata)
   {
      DisposeDTObject(dtobj);
      FreeBitMap(data->picdata->bmap);
      return 0;
   }

   data->imgsize = data->picdata->width*data->picdata->height*4;
   data->img_w   = data->picdata->width;
   data->img_h   = data->picdata->height;
   data->active  = TRUE;

   DoMethod(dtobj, PDTM_READPIXELARRAY, data->imgdata, PBPAFMT_ARGB, data->picdata->width<<2, 0, 0, data->picdata->width, data->picdata->height);
   DisposeDTObject(dtobj);
   FreeBitMap(data->picdata->bmap);
   return 1;
}
/*=*/

/*=----------------------------- Render_Setdata() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Setdata(struct IClass *cl, Object *obj)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   data->decdata = GetDecDatabuf();

   return 0;
}
/*=*/

/*=----------------------------- Render_Setsize() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static ULONG Render_Setsize(struct IClass *cl, Object *obj)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);

   data->decode_size = GetDecodedSize();

   return 0;
}
/*=*/

/*=----------------------------- Render_SetPixels() --------------------------*
 * Shows ready-made ARGB pixels instead of a picture decoded by datatypes.    *
 * The pixels are copied, so the caller keeps ownership of its buffer.        *
 *----------------------------------------------------------------------------*/
static ULONG Render_SetPixels(struct IClass *cl, Object *obj, struct MUIP_SetPixels *msg)
{
   struct RenderData *data = (struct RenderData *)INST_DATA(cl, obj);
   LONG size;

   data->active = FALSE;
   data->scaled_valid = FALSE;

   if (!msg->pixels || msg->width <= 0 || msg->height <= 0)
      return 0;

   size = msg->width * msg->height * 4;

   if (!data->imgdata || data->imgsize != size)
   {
      if (data->imgdata)
         FreeVec(data->imgdata);

      data->imgsize = 0;

      if (!(data->imgdata = AllocVec(size, MEMF_ANY)))
         return 0;

      data->imgsize = size;
   }

   CopyMem(msg->pixels, data->imgdata, size);

   data->img_w  = msg->width;
   data->img_h  = msg->height;
   data->active = TRUE;
   return 1;
}
/*=*/

/*=----------------------------- DISPATCHER ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
DISPATCHER(Render)
{
   switch (msg->MethodID)
   {
      case OM_NEW             : return Render_New       (cl, obj, (APTR)msg); break;
      case OM_DISPOSE         : return Render_Dispose   (cl, obj, (APTR)msg); break;
      case OM_SET             : return Render_Set       (cl, obj, (APTR)msg); break;
      case OM_GET             : return Render_Get       (cl, obj, (APTR)msg); break;
      case MUIM_Setup         : return Render_Setup     (cl, obj, (APTR)msg); break;
      case MUIM_Cleanup       : return Render_Cleanup   (cl, obj, (APTR)msg); break;
      case MUIM_AskMinMax     : return Render_Askminmax (cl, obj, (APTR)msg); break;
      case MUIM_Draw          : return Render_Draw      (cl, obj, (APTR)msg); break;
      case MUIM_Show          : return Render_Show      (cl, obj, (APTR)msg); break;
      case MUIM_HandleInput   : return Render_Input     (cl, obj, (APTR)msg); break;
      case MUIM_DecodeImage   : return Render_Decode    (cl, obj);            break;
      case MUIM_SetDecdata    : return Render_Setdata   (cl, obj);            break;
      case MUIM_SetDecsize    : return Render_Setsize   (cl, obj);            break;
      case MUIM_SetPixels     : return Render_SetPixels (cl, obj, (APTR)msg); break;
   }

   return DoSuperMethodA(cl, obj, msg);
}
DISPATCHER_END
/*=*/


/*=----------------------------- Cleanup_Render() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void Cleanup_Render(struct MUI_CustomClass *mcc)
{
   if (mcc) MUI_DeleteCustomClass(mcc);
}
/*=*/

/*=----------------------------- Init_Render() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
struct MUI_CustomClass *Init_Render(void)
{
   struct MUI_CustomClass *mcc = NULL;

   mcc = MUI_CreateCustomClass(NULL, MUIC_Area, NULL, sizeof(struct RenderData), DISPATCHER_REF(Render));
   return(mcc);
}
/*=*/
