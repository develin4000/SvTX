/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : lang.h                        =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

User interface strings in the language of the selected provider.
*/

#ifndef __LANG_H__
#define __LANG_H__

/* Languages (struct Provider's 'language') */
enum
{
   LANG_SV,    // Swedish
   LANG_NL,    // Dutch
   LANG_FI,    // Finnish
   LANG_DE,    // German
   LANG_HR,    // Croatian
   LANG_SL,    // Slovenian
   LANG_DA,    // Danish
   LANG_FR,    // French
   LANG_IT,    // Italian
   LANG_IS,    // Icelandic
   LANG_COUNT
};

/* Strings. The printf formats take the same arguments in every language. */
enum
{
   STR_WELCOME,        // Status text at start
   STR_INDEX,          // Title of the index cycle gadget
   STR_PAGE,           // "Page %d"
   STR_PAGE_SUB,       // "Page %d, sub-page %d of %d%s" (%s: "+" if more may come)
   STR_OPENING_PAGE,   // "Opening page %d..."
   STR_OPENING_SUB,    // "Opening sub-page..."
   STR_NOT_FOUND,      // "Page %d could not be loaded"
   STR_ERR_FETCH,      // A download failed
   STR_ERR_PARSE,      // The data could not be read
   STR_COUNT
};

const char *GetString(int id);   // In the current provider's language

#endif // __LANG_H__
