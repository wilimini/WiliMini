/*
 * gps-probe: start the PSP GPS accessory stack and print what
 * sceUsbGpsGetData returns, on screen and to gps-probe.log next to the EBOOT.
 * Used to test tools/psp-usb-accessories/gps_emu.py. Press START to exit.
 */
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <pspusb.h>
#include <pspusbacc.h>
#include <pspusbgps.h>
#include <psputility.h>
#include <psputility_usbmodules.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("gps-probe", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);

static FILE *g_log;

static void say(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	pspDebugScreenPrintf("%s\n", line);
	if (g_log) {
		fprintf(g_log, "%s\n", line);
		fflush(g_log);
	}
}

static int exit_callback(int arg1, int arg2, void *common)
{
	sceKernelExitGame();
	return 0;
}

static int callback_thread(SceSize args, void *argp)
{
	int cbid = sceKernelCreateCallback("exit", exit_callback, NULL);
	sceKernelRegisterExitCallback(cbid);
	sceKernelSleepThreadCB();
	return 0;
}

static int step(const char *what, int ret)
{
	say("%-34s 0x%08x", what, ret);
	return ret;
}

static void load_modules(void)
{
	if (step("sceUtilityLoadModule(USB_GPS)", sceUtilityLoadModule(PSP_MODULE_USB_GPS)) >= 0)
		return;
	/* Older interface, for firmware where the module ID is not accepted. */
	step("sceUtilityLoadUsbModule(ACC)", sceUtilityLoadUsbModule(PSP_USB_MODULE_ACC));
	step("sceUtilityLoadUsbModule(GPS)", sceUtilityLoadUsbModule(PSP_USB_MODULE_GPS));
}

int main(int argc, char **argv)
{
	SceUsbGpsPositionData pos;
	SceUsbGpsSatelliteData sat;
	SceCtrlData pad;
	int opened = 0, n = 0;
	u32 state = 0;
	char path[256];

	SceUID th = sceKernelCreateThread("cb", callback_thread, 0x11, 0x1000, 0, NULL);
	if (th >= 0)
		sceKernelStartThread(th, 0, NULL);

	pspDebugScreenInit();
	if (argc > 0 && argv[0]) {
		char *slash;
		snprintf(path, sizeof(path), "%s", argv[0]);
		slash = strrchr(path, '/');
		if (slash) {
			strcpy(slash + 1, "gps-probe.log");
			g_log = fopen(path, "w");
		}
	}

	load_modules();
	step("sceUsbStart(bus)", sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0));
	step("sceUsbStart(acc)", sceUsbStart(PSP_USBACC_DRIVERNAME, 0, 0));
	step("sceUsbStart(gps)", sceUsbStart(PSP_USBGPS_DRIVERNAME, 0, 0));
	step("sceUsbActivate(0x283)", sceUsbActivate(PSP_USBGPS_PID));

	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
	for (;;) {
		sceCtrlPeekBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_START)
			break;
		if (!opened) {
			int auth = sceUsbAccGetAuthStat();
			if (n % 10 == 0)
				say("usb state 0x%x auth 0x%08x", sceUsbGetState(), auth);
			if (auth == 0) {
				opened = step("sceUsbGpsOpen", sceUsbGpsOpen()) >= 0;
				if (opened)
					pspDebugScreenClear();
			}
		} else {
			int ret;
			memset(&pos, 0, sizeof(pos));
			memset(&sat, 0, sizeof(sat));
			sceUsbGpsGetState(&state);
			ret = sceUsbGpsGetData(&pos, &sat);
			pspDebugScreenSetXY(0, 0);
			say("#%d GetData 0x%08x state %u                ", n, ret, (unsigned)state);
			say("%04d-%02d-%02d %02d:%02d:%02d UTC mode %d quality %d hdop %.1f",
			    pos.datetime.year, pos.datetime.month, pos.datetime.day,
			    pos.datetime.hour, pos.datetime.minute, pos.datetime.second,
			    pos.mode, pos.quality, (double)pos.hdop);
			say("lat %.6f lon %.6f alt %.1f m", (double)pos.latitude,
			    (double)pos.longitude, (double)pos.altitude);
			say("speed %.1f km/h course %.1f deg  sats %d   ", (double)pos.speed,
			    (double)pos.course, sat.num_sv_view);
			for (int i = 0; i < sat.num_sv_view && i < 12; i++)
				say("  sv %2d el %2d az %3d snr %2d %s   ", sat.sv_view[i].id,
				    sat.sv_view[i].elev, sat.sv_view[i].azimuth,
				    sat.sv_view[i].snr, sat.sv_view[i].used ? "used" : "");
		}
		n++;
		sceDisplayWaitVblankStart();
		sceKernelDelayThread(opened ? 1000000 : 500000);
	}

	if (opened)
		step("sceUsbGpsClose", sceUsbGpsClose());
	step("sceUsbDeactivate", sceUsbDeactivate(PSP_USBGPS_PID));
	step("sceUsbStop(gps)", sceUsbStop(PSP_USBGPS_DRIVERNAME, 0, 0));
	step("sceUsbStop(acc)", sceUsbStop(PSP_USBACC_DRIVERNAME, 0, 0));
	step("sceUsbStop(bus)", sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0));
	if (g_log)
		fclose(g_log);
	sceKernelExitGame();
	return 0;
}
