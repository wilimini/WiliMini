TARGET = cam-probe
OBJS = main.o

CFLAGS = -O2 -G0 -Wall -std=gnu99
LIBS = -lpspusbcam -lpspusbacc -lpspusb -lpspjpeg

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Camera probe

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
