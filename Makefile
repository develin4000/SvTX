#->============================================<-
#->= SvTX - (c) Copyright 2022, 2026 OnyxSoft =<-
#->============================================<-
#->= Version  : 1.0                           =<-
#->= File     : Makefile                      =<-
#->= Author   : Stefan Blixth                 =<-
#->= Compiled : 2026-11-24                    =<-
#->============================================<-

#
# Application specific stuff
#

APPNAME				= SvTX

APP_MORPHOS			= $(APPNAME)
APP_MORPHOS_DB		= $(APPNAME)_db

#
# Compiler tools assign
#
CC_MORPHOS			= ppc-morphos-gcc-9
STRIP_MORPHOS		= ppc-morphos-strip


#
# Platform specific compiler and linker flags 
#
CFLG_MOS			= -noixemul -D__AMIGADATE__=\"$(shell date "+%d.%m.%y")\" -O2
LFLG_MOS			=
OPTS_MOS			=
OBJS_MOS				= $(APPNAME)_morphos.o

CFLG_MOS_DB			= -noixemul -D__AMIGADATE__=\"$(shell date "+%d.%m.%y")\" -DUSEDEBUG
LFLG_MOS_DB			= -ldebug
OPTS_MOS_DB			=
OBJS_MOS_DB			= $(APPNAME)_morphos_db.o

#
# Source & include files
#
SOURCE_APP			= main.c rendermcc.c urlparser.c provider_svt.c provider_nos.c provider_yle.c provider_orf.c provider_hrt.c provider_rtvslo.c provider_dr.c provider_ard.c provider_hrtext.c provider_srg.c provider_ruv.c ttxdraw.c lang.c base64.c

.PHONY:	clean usage


usage:
	@echo ""
	@echo "  Application - $(APPNAME)"
	@echo " +-------------------------------------------------------------------+"
	@echo " | clean       - Deletes all files in the obj & release-directories. |"
	@echo " | all         - Make all of the options below                       |"
	@echo " +-------------------------------------------------------------------+"
	@echo " | morphos     - Compiles a binary for MorphOS.                      |"
	@echo " | morphos_db  - Compiles a debug-enabled binary for MorphOS.        |"
	@echo " +-------------------------------------------------------------------+"
	@echo ""

all:	morphos morphos_db

clean:
	@echo "Cleaning up..."
	@echo ""
	rm -f $(APP_MORPHOS)
	rm -f $(APP_MORPHOS_DB)
	@echo ""
	@echo "Done."


morphos_db: $(APP_MORPHOS_DB)
	@echo ""
	@echo "Debug-enabled MorphOS binary sucessfully built..."
	@echo ""

$(APP_MORPHOS_DB):	$(SOURCE_APP)
	$(CC_MORPHOS) $(SOURCE_APP) $(CFLG_MOS_DB) $(OPTS_MOS_DB) $(LFLG_MOS_DB) -o $(APP_MORPHOS_DB)


morphos: $(APP_MORPHOS)
	@echo ""
	@echo "MorphOS binary sucessfully built..."
	@echo ""

$(APP_MORPHOS):	$(SOURCE_APP)
	$(CC_MORPHOS) $(SOURCE_APP) $(OPTS_MOS) $(CFLG_MOS) -o $(APP_MORPHOS)
	$(STRIP_MORPHOS) $(APP_MORPHOS)
