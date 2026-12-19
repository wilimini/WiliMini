TARGET = gps-probe
OBJS = main.o

CFLAGS = -O2 -G0 -Wall -std=gnu99
LIBS = -lpspusbgps -lpspusbacc -lpspusb

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = GPS probe

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
