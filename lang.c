/*
->============================================<-
->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
->============================================<-
->= Version  : 1.0                           =<-
->= File     : lang.c                        =<-
->= Author   : Stefan Blixth                 =<-
->= Compiled : 2026-11-24                    =<-
->============================================<-

User interface strings in the language of the selected provider.

The strings are Latin-1, written with octal escapes so that this file stays
plain ASCII: \344 a-umlaut, \366 o-umlaut, \345 a-ring, \346 ae, \326
O-umlaut, \305 A-ring, \351 e-acute, \352 e-circumflex, \355 i-acute, \363
o-acute, \360 eth. Croatian and Slovenian letters with caron (c, s, z)
and c-acute are not in Latin-1, so those words are written without them.
*/

#include "main.h"

static const char *strings[LANG_COUNT][STR_COUNT] =
{
   {  // LANG_SV
      "V\344lkommen till SvTX",
      "Inneh\345ll...",
      "Sida %d",
      "Sida %d, Undersida %d av %d%s",
      "\326ppnar sida %d...",
      "\326ppnar undersida...",
      "Sida %d kunde inte laddas",
      "Fel vid h\344mtning av data...",
      "Kunde inte tolka data...",
   },
   {  // LANG_NL
      "Welkom bij SvTX",
      "Inhoud...",
      "Pagina %d",
      "Pagina %d, subpagina %d van %d%s",
      "Pagina %d openen...",
      "Subpagina openen...",
      "Pagina %d kon niet worden geladen",
      "Fout bij ophalen van gegevens...",
      "Fout bij verwerken van gegevens...",
   },
   {  // LANG_FI
      "Tervetuloa SvTX:\344\344n",
      "Sis\344lt\366...",
      "Sivu %d",
      "Sivu %d, alasivu %d/%d%s",
      "Avataan sivua %d...",
      "Avataan alasivua...",
      "Sivua %d ei voitu ladata",
      "Virhe tietojen haussa...",
      "Virhe tietojen k\344sittelyss\344...",
   },
   {  // LANG_DE
      "Willkommen bei SvTX",
      "Inhalt...",
      "Seite %d",
      "Seite %d, Unterseite %d von %d%s",
      "\326ffne Seite %d...",
      "\326ffne Unterseite...",
      "Seite %d konnte nicht geladen werden",
      "Fehler beim Abrufen der Daten...",
      "Fehler beim Verarbeiten der Daten...",
   },
   {  // LANG_HR
      "Dobrodosli u SvTX",
      "Sadrzaj...",
      "Stranica %d",
      "Stranica %d, podstranica %d od %d%s",
      "Otvaram stranicu %d...",
      "Otvaram podstranicu...",
      "Stranicu %d nije moguce ucitati",
      "Pogreska pri dohvacanju podataka...",
      "Pogreska pri obradi podataka...",
   },
   {  // LANG_SL
      "Dobrodosli v SvTX",
      "Kazalo...",
      "Stran %d",
      "Stran %d, podstran %d od %d%s",
      "Odpiram stran %d...",
      "Odpiram podstran...",
      "Strani %d ni bilo mogoce naloziti",
      "Napaka pri prenosu podatkov...",
      "Napaka pri obdelavi podatkov...",
   },
   {  // LANG_DA
      "Velkommen til SvTX",
      "Indhold...",
      "Side %d",
      "Side %d, underside %d af %d%s",
      "\305bner side %d...",
      "\305bner underside...",
      "Side %d kunne ikke indl\346ses",
      "Fejl ved hentning af data...",
      "Fejl ved behandling af data...",
   },
   {  // LANG_FR
      "Bienvenue dans SvTX",
      "Sommaire...",
      "Page %d",
      "Page %d, sous-page %d sur %d%s",
      "Ouverture de la page %d...",
      "Ouverture de la sous-page...",
      "La page %d n'a pas pu \352tre charg\351e",
      "Erreur lors du t\351l\351chargement des donn\351es...",
      "Erreur lors du traitement des donn\351es...",
   },
   {  // LANG_IT
      "Benvenuti in SvTX",
      "Indice...",
      "Pagina %d",
      "Pagina %d, sottopagina %d di %d%s",
      "Apertura pagina %d...",
      "Apertura sottopagina...",
      "Impossibile caricare la pagina %d",
      "Errore durante il download dei dati...",
      "Errore durante l'elaborazione dei dati...",
   },
   {  // LANG_IS
      "Velkomin \355 SvTX",
      "Efnisyfirlit...",
      "S\355\360a %d",
      "S\355\360a %d, undirs\355\360a %d af %d%s",
      "Opna s\355\360u %d...",
      "Opna undirs\355\360u...",
      "Ekki t\363kst a\360 hla\360a s\355\360u %d",
      "Villa vi\360 a\360 s\346kja g\366gn...",
      "Villa vi\360 lestur gagna...",
   },
};


/*=----------------------------- GetString() ---------------------------------*
 * Returns string 'id' in the language of the current provider.               *
 *----------------------------------------------------------------------------*/
const char *GetString(int id)
{
   int lang = GetProvider()->language;

   if (lang < 0 || lang >= LANG_COUNT)
      lang = LANG_SV;

   if (id < 0 || id >= STR_COUNT)
      return "";

   return strings[lang][id];
}
/*=*/
