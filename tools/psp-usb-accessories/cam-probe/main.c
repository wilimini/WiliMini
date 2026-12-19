/*
 * cam-probe: start the PSP camera driver stack, show the video it receives,
 * and log frame sizes to cam-probe.log next to the EBOOT. The first frame is
 * also saved there as cam-probe.jpg. Used to test
 * tools/psp-usb-accessories/cam_emu.py. Press START to exit.
 */
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspjpeg.h>
#include <pspkernel.h>
#include <pspusb.h>
#include <pspusbacc.h>
#include <pspusbcam.h>
#include <psputility.h>
#include <psputility_usbmodules.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("cam-probe", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define WIDTH 480
#define HEIGHT 272
#define MAX_FRAME (32 * 1024)

static u8 g_work[68 * 1024] __attribute__((aligned(64)));
static u8 g_frame[MAX_FRAME] __attribute__((aligned(64)));
static u32 g_rgba[WIDTH * HEIGHT] __attribute__((aligned(64)));
static FILE *g_log;
static char g_dir[256];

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

static int step(const char *what, int ret)
{
	say("%-34s 0x%08x", what, ret);
	return ret;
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

static void load_modules(void)
{
	step("sceUtilityLoadModule(AVCODEC)", sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC));
	if (step("sceUtilityLoadModule(USB_CAM)", sceUtilityLoadModule(PSP_MODULE_USB_CAM)) >= 0)
		return;
	step("sceUtilityLoadUsbModule(ACC)", sceUtilityLoadUsbModule(PSP_USB_MODULE_ACC));
	step("sceUtilityLoadUsbModule(CAM)", sceUtilityLoadUsbModule(PSP_USB_MODULE_CAM));
}

static void save_first_frame(int size)
{
	char path[300];
	FILE *f;
	snprintf(path, sizeof(path), "%scam-probe.jpg", g_dir);
	f = fopen(path, "wb");
	if (f) {
		fwrite(g_frame, 1, size, f);
		fclose(f);
	}
}

static void show(void)
{
	u32 *vram = (u32 *)(0x44000000);
	for (int y = 0; y < HEIGHT; y++)
		memcpy(vram + y * 512, g_rgba + y * WIDTH, WIDTH * 4);
}

int main(int argc, char **argv)
{
	PspUsbCamSetupVideoParam param;
	SceCtrlData pad;
	int started = 0, frames = 0, n = 0, jpeg = -1;
	unsigned last_size = 0;

	SceUID th = sceKernelCreateThread("cb", callback_thread, 0x11, 0x1000, 0, NULL);
	if (th >= 0)
		sceKernelStartThread(th, 0, NULL);

	pspDebugScreenInit();
	if (argc > 0 && argv[0]) {
		char path[300];
		char *slash;
		snprintf(g_dir, sizeof(g_dir), "%s", argv[0]);
		slash = strrchr(g_dir, '/');
		if (slash) {
			slash[1] = 0;
			snprintf(path, sizeof(path), "%scam-probe.log", g_dir);
			g_log = fopen(path, "w");
		}
	}

	load_modules();
	if (step("sceJpegInitMJpeg", sceJpegInitMJpeg()) >= 0)
		jpeg = step("sceJpegCreateMJpeg", sceJpegCreateMJpeg(WIDTH, HEIGHT));
	step("sceUsbStart(bus)", sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0));
	step("sceUsbStart(acc)", sceUsbStart(PSP_USBACC_DRIVERNAME, 0, 0));
	step("sceUsbStart(cam)", sceUsbStart(PSP_USBCAM_DRIVERNAME, 0, 0));
	step("sceUsbActivate(0x282)", sceUsbActivate(PSP_USBCAM_PID));

	sceCtrlSetSamplingCycle(0);
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
	for (;;) {
		sceCtrlPeekBufferPositive(&pad, 1);
		if (pad.Buttons & PSP_CTRL_START)
			break;
		if (!started) {
			int auth = sceUsbAccGetAuthStat();
			if (n++ % 10 == 0)
				say("usb state 0x%x auth 0x%08x", sceUsbGetState(), auth);
			if (auth == 0) {
				memset(&param, 0, sizeof(param));
				param.size = sizeof(param);
				param.resolution = PSP_USBCAM_RESOLUTION_480_272;
				param.framerate = PSP_USBCAM_FRAMERATE_30_FPS;
				param.wb = PSP_USBCAM_WB_AUTO;
				param.saturation = 125;
				param.brightness = 100;
				param.contrast = 64;
				param.effectmode = PSP_USBCAM_EFFECTMODE_NORMAL;
				param.framesize = MAX_FRAME;
				param.evlevel = PSP_USBCAM_EVLEVEL_0_0;
				if (step("sceUsbCamSetupVideo",
					 sceUsbCamSetupVideo(&param, g_work, sizeof(g_work))) >= 0)
					started = step("sceUsbCamStartVideo", sceUsbCamStartVideo()) >= 0;
			}
			sceKernelDelayThread(500000);
			continue;
		}
		int size = sceUsbCamReadVideoFrameBlocking(g_frame, sizeof(g_frame));
		if (size < 0) {
			say("ReadVideoFrameBlocking 0x%08x", size);
			sceKernelDelayThread(100000);
			continue;
		}
		if (frames == 0) {
			save_first_frame(size);
			say("first frame %d bytes: %02x %02x %02x %02x", size, g_frame[0], g_frame[1],
			    g_frame[2], g_frame[3]);
		}
		frames++;
		last_size = size;
		if (jpeg >= 0 && sceJpegDecodeMJpeg(g_frame, size, (u8 *)g_rgba, 0) >= 0)
			show();
		if (frames % 30 == 0 && g_log) {
			fprintf(g_log, "frames %d last %u bytes\n", frames, last_size);
			fflush(g_log);
		}
	}

	if (started)
		step("sceUsbCamStopVideo", sceUsbCamStopVideo());
	say("frames received: %d", frames);
	step("sceUsbDeactivate", sceUsbDeactivate(PSP_USBCAM_PID));
	step("sceUsbStop(cam)", sceUsbStop(PSP_USBCAM_DRIVERNAME, 0, 0));
	step("sceUsbStop(acc)", sceUsbStop(PSP_USBACC_DRIVERNAME, 0, 0));
	step("sceUsbStop(bus)", sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0));
	if (jpeg >= 0) {
		sceJpegDeleteMJpeg();
		sceJpegFinishMJpeg();
	}
	if (g_log)
		fclose(g_log);
	sceKernelExitGame();
	return 0;
}
