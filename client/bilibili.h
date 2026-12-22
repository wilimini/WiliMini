#ifndef BILIBILI_H
#define BILIBILI_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "psp_video.h"
#define HOME_COUNT 6
#define BILI_STREAM_SEGMENTS 8
#define BILI_MEDIA_URLS 4
/* Storage device prefix ("ms0:", "ef0:", "host0:"), set once at startup after chdir(). */
extern const char *client_storage_device;
typedef struct {
    char bvid[24], title[256], author[96], picture[512];
    long long cid, views;
    int duration;
} BiliVideo;
typedef struct { BiliVideo videos[HOME_COUNT]; int count, page, cached; } BiliHome;
typedef struct {
    char url[4096];
    unsigned long long size;
    int count;
    struct {
        char url[4096];
        unsigned long long size;
    } segments[BILI_STREAM_SEGMENTS];
} BiliStream;
typedef struct BiliStreamCache BiliStreamCache;
typedef struct BiliRangeStream BiliRangeStream;
typedef struct BiliLiveStream BiliLiveStream;
typedef struct {
    const char *url;
    const char *backups[BILI_MEDIA_URLS - 1];
    int backup_count;
} BiliMediaUrl;
typedef struct {
    int streaming;
    char path[256];
    BiliStreamCache *stream;
    BiliRangeStream *video;
    BiliRangeStream *audio;
    BiliLiveStream *live;
    int quality, quality_count, qualities[3];
} BiliPlayback;
int bili_parse_home(const char *text, BiliHome *out);
int bili_parse_stream(const char *text, BiliStream *out);
int bili_home(int page, BiliHome *out);
int bili_prepare_playback(const BiliVideo *video, BiliPlayback *out);
int bili_prepare_stream_playback(const BiliStream *stream, const char *cache_key, BiliPlayback *out);
int bili_prepare_live_playback(const char *url, BiliPlayback *out);
const PspVideoSource *bili_live_source(BiliLiveStream *stream, int audio);
int bili_live_finish(BiliLiveStream *stream);
void bili_set_video_range_cache(unsigned bytes);
int bili_prepare_range_playback(const BiliVideo *video, const BiliMediaUrl *video_url,
                                const BiliMediaUrl *audio_url, BiliPlayback *out);
int bili_prepare_audio_playback(const BiliMediaUrl *audio_url, BiliPlayback *out);
const PspVideoSource *bili_playback_source(const BiliPlayback *playback);
const PspVideoSource *bili_playback_audio_source(const BiliPlayback *playback);
int bili_playback_http_status(const BiliPlayback *playback);
int bili_finish_playback(BiliPlayback *playback);
int network_init(void);
int network_connect(void);
int network_ready(void);
/* Power callback publishes state only; callback thread applies APCTL disconnect. */
void network_set_suspended(int suspended);
void network_poll_power(void);
/* Requests from an earlier connection lifetime must fail even after wake. */
unsigned network_generation(void);
int network_interrupted(unsigned generation);
const char *network_progress_message(void);
void network_progress_reset(void);
int network_has_profile(void);
void network_remember_profile(void);
void network_close(void);
/* Only when the UI worker is joined; active range handles are separate. */
void network_trim_idle_http(void);
/* Resolver result storage lock; network_init()/network_close() own the lifetime. */
void psp_dns_init(void);
void psp_dns_shutdown(void);
/* Syncs process UTC clock offset once via SNTP (UDP 123) after Wi-Fi connects.
 * Returns 0 if synced, -1 otherwise. */
int psp_clock_sync_sntp(void);
extern volatile int transfer_cancel;
extern volatile unsigned transfer_kb, transfer_total_kb;
extern char network_error[160];
/* C ABI used by the C++17 Wiliwili-compatible API layer. The returned text is
 * allocated with malloc() and must be released with bili_http_free(). */
#define BILI_HTTP_RAM_THRESHOLD (512u * 1024u)
#define BILI_HTTP_SPILL_LIMIT (16u * 1024u * 1024u)
#define BILI_HTTP_SPILL_PREFIX "http_spill_"
enum {
    BILI_HTTP_OK,
    BILI_HTTP_CANCELLED,
    BILI_HTTP_DISCONNECTED,
    BILI_HTTP_MEMORY,
    BILI_HTTP_TRANSPORT,
    BILI_HTTP_STATUS,
    BILI_HTTP_IO
};
typedef struct {
    char *text;
    char body_path[256]; /* Temporary storage path when response exceeded RAM threshold. */
    size_t body_bytes;
    int spilled;
    int failure, transport_code, status;
    char cookies[4096];
} BiliHttpResponse;
int bili_http_credential_host(const char *url);
int bili_http_login_host(const char *url);
size_t bili_http_capture_cookie(char *data, size_t size, size_t count, void *response);
int bili_http_get_response_cancel(const char *url, BiliHttpResponse *out, size_t max_bytes, volatile int *cancel);
int bili_http_get_response_spill(const char *url, BiliHttpResponse *out, size_t ram_threshold,
                                 size_t max_spill_bytes, volatile int *cancel);
int bili_http_get_response(const char *url, BiliHttpResponse *out, size_t max_bytes);
int bili_http_post_response(const char *url, const char *form, BiliHttpResponse *out, size_t max_bytes);
/* Called only between joined jobs; credentials are scoped to API/passport HTTPS. */
void bili_http_set_session(const char *cookies);
int bili_http_get_text(const char *url,char **out,size_t max_bytes);
int bili_http_download(const char *url,const char *path,size_t max_bytes);
int bili_http_download_memory(const char *url,unsigned char **out,size_t *out_bytes,size_t max_bytes);
void bili_http_free(void *memory);
#ifdef __cplusplus
}
#endif
#endif
