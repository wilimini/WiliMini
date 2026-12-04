/* Firmware libc time can expose seconds since midnight under PSPLink. Use
 * the RTC epoch for libc consumers, including mbedTLS certificate validity.
 * On Wi-Fi connect, psp_clock_sync_sntp() queries public SNTP servers over
 * UDP 123 (with fallback) and applies an in-process UTC offset without needing
 * kernel RTC privileges. */
#include "bilibili.h"
#include <wili_log.h>
#include <pspkernel.h>
#include <pspnet_inet.h>
#include <psprtc.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <errno.h>

#define UNIX_EPOCH_SEC 62135596800LL
#define NTP_UNIX_DELTA 2208988800u
/* 2024-01-01 00:00:00 UTC in NTP epoch seconds (sanity floor). */
#define NTP_MIN_VALID_SEC (NTP_UNIX_DELTA + 1704067200u)

static const char *const kSntpServers[] = {
    "ntp.aliyun.com",
    "ntp.tencent.com",
    "cn.pool.ntp.org",
    "pool.ntp.org",
    "time.cloudflare.com",
};

static volatile int32_t sntp_offset_sec;
static volatile int sntp_syncing;
static volatile int sntp_synced;
static uint64_t sntp_last_attempt_us;

static int raw_rtc_utc(int64_t *sec_out, suseconds_t *usec_out) {
    u64 tick;
    if (sceRtcGetCurrentTick(&tick) < 0) return -1;
    *sec_out = (int64_t)(tick / 1000000ULL) - UNIX_EPOCH_SEC;
    if (usec_out) *usec_out = (suseconds_t)(tick % 1000000ULL);
    return 0;
}

static int utc_time(struct timeval *tv) {
    int64_t sec;
    suseconds_t usec;
    if (raw_rtc_utc(&sec, &usec) < 0) { errno = EINVAL; return -1; }
    sec += (int64_t)sntp_offset_sec;
    if (sec < 0) { errno = EINVAL; return -1; }
    tv->tv_sec = (time_t)sec;
    tv->tv_usec = usec;
    return 0;
}

static int sntp_query_host(const char *host, uint32_t *unix_sec_out) {
    struct hostent *he = gethostbyname(host);
    if (!he || !he->h_addr_list || !he->h_addr_list[0]) return -1;

    struct sockaddr_in dest;
    memset(&dest, 0, sizeof(dest));
    dest.sin_len = sizeof(dest);
    dest.sin_family = AF_INET;
    dest.sin_port = htons(123);
    memcpy(&dest.sin_addr, he->h_addr_list[0], 4);

    int fd = sceNetInetSocket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    unsigned timeout = 250000;
    unsigned char req[48];
    unsigned char reply[64];
    memset(req, 0, sizeof(req));
    req[0] = 0x23; /* LI=0, VN=4, Mode=3 (client) */

    int ok = -1;
    if (sceNetInetSetsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) >= 0 &&
        sceNetInetSetsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) >= 0 &&
        sceNetInetConnect(fd, (struct sockaddr *)&dest, sizeof(dest)) >= 0 &&
        sceNetInetSend(fd, req, sizeof(req), 0) == sizeof(req)) {
        const SceInt64 deadline = sceKernelGetSystemTimeWide() + 1500000;
        while (!transfer_cancel && sceKernelGetSystemTimeWide() < deadline) {
            SceNetInetPollfd wait = {.fd = fd, .events = SCE_NET_INET_POLLIN};
            int ready = sceNetInetPoll(&wait, 1, 100);
            if (ready <= 0) continue;
            if (wait.revents & (SCE_NET_INET_POLLERR | SCE_NET_INET_POLLHUP | SCE_NET_INET_POLLNVAL)) break;
            int bytes = (int)sceNetInetRecv(fd, reply, sizeof(reply), 0);
            if (bytes < 48) continue;
            const unsigned li = (reply[0] >> 6) & 3u;
            const unsigned mode = reply[0] & 7u;
            const unsigned stratum = reply[1];
            if (li == 3u || (mode != 4u && mode != 5u) || stratum == 0u) break;
            const uint32_t ntp_sec = ((uint32_t)reply[40] << 24) | ((uint32_t)reply[41] << 16) |
                                     ((uint32_t)reply[42] << 8) | (uint32_t)reply[43];
            if (ntp_sec < NTP_MIN_VALID_SEC) break;
            *unix_sec_out = ntp_sec - NTP_UNIX_DELTA;
            ok = 0;
            break;
        }
    }
    sceNetInetClose(fd);
    return ok;
}

int psp_clock_sync_sntp(void) {
    if (sntp_synced) return 0;
    if (transfer_cancel) return -1;
    const uint64_t now = (uint64_t)sceKernelGetSystemTimeWide();
    /* Avoid stalling back-to-back requests when UDP 123 is blocked. */
    if (sntp_last_attempt_us && now - sntp_last_attempt_us < 30000000ULL) return -1;
    if (__atomic_exchange_n(&sntp_syncing, 1, __ATOMIC_ACQUIRE)) {
        while (sntp_syncing && !transfer_cancel) sceKernelDelayThread(20000);
        return sntp_synced ? 0 : -1;
    }

    int result = -1;
    const size_t count = sizeof(kSntpServers) / sizeof(kSntpServers[0]);
    for (size_t i = 0; i < count && !transfer_cancel; ++i) {
        uint32_t unix_sec = 0;
        if (sntp_query_host(kSntpServers[i], &unix_sec) == 0) {
            int64_t rtc_sec = 0;
            if (raw_rtc_utc(&rtc_sec, NULL) == 0) {
                int64_t delta = (int64_t)unix_sec - rtc_sec;
                if (delta > INT32_MAX) delta = INT32_MAX;
                if (delta < INT32_MIN) delta = INT32_MIN;
                sntp_offset_sec = (int32_t)delta;
                sntp_synced = 1;
                WLOG_I(WLC_NET, "sntp synced server=%s offset_s=%d",
                       kSntpServers[i], (int)sntp_offset_sec);
                result = 0;
                break;
            }
        }
    }
    if (result < 0) WLOG_W(WLC_NET, "sntp sync failed across %u servers", (unsigned)count);
    sntp_last_attempt_us = (uint64_t)sceKernelGetSystemTimeWide();
    __atomic_store_n(&sntp_syncing, 0, __ATOMIC_RELEASE);
    return result;
}

int __wrap_gettimeofday(struct timeval *tv, void *zone) {
    (void)zone;
    if (!tv) { errno = EINVAL; return -1; }
    return utc_time(tv);
}

time_t __wrap_time(time_t *out) {
    struct timeval tv;
    time_t value = utc_time(&tv) < 0 ? (time_t)-1 : tv.tv_sec;
    if (out) *out = value;
    return value;
}
