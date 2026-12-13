# Run in a separate build directory using tools/build.sh.
TARGET = frenzy
OBJS = main.o game.o levels.o render.o records.o profile.o savedata.o psp_store.o sound.o mixer.o
INCDIR = ../src ../generated
VPATH = ../src
CFLAGS = -O2 -G0 -std=gnu11 -Wall -Wextra -Werror -MMD -MP
LIBS = -lpspgu -lpspaudio -lm
BUILD_PRX = 1
PSP_LARGE_MEMORY = 0
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Feeding Frenzy
PSP_EBOOT_ICON = ../generated/ICON0.PNG
PSP_EBOOT_PIC1 = ../generated/PIC1.PNG
PSP_EBOOT_PSAR = ../generated/SAVEICON.PNG
SFOFLAGS = -s APP_VER=00.66
ifeq ($(QA),1)
CFLAGS += -DFF_SMOKE -I../tests
PSP_EBOOT_TITLE = Feeding Frenzy QA
endif
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
PARAM.SFO: ../Makefile
EBOOT.PBP: $(PSP_EBOOT_ICON) $(PSP_EBOOT_PIC1) $(PSP_EBOOT_PSAR)
-include $(OBJS:.o=.d)
