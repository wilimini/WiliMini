#include "bitmap_font.hpp"
#include "button_icons.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace {
struct Record {
    uint32_t cp;
    uint8_t size, advance, width, height;
    uint32_t offset;
};
static_assert(sizeof(Record) == 12, "Font index layout");
struct GlyphRange {
    uint32_t first, last, index;
    uint8_t size, width, height;
};
struct FontIndex {
    FILE* file = nullptr;
    std::string path;
    // Five bytes per glyph, in separate arrays to keep the offsets aligned.
    std::vector<uint32_t> offsets;
    std::vector<uint8_t> advances;
    std::vector<GlyphRange> ranges;
    long dataOffset = 0;

    bool open(const char* path);
    void close();
    bool read(uint32_t count);
    bool find(uint32_t cp, int size, Record& record) const;
    bool pixels(const Record& record, unsigned char* out, size_t capacity);
};
FontIndex bodyFont, lyricsFont;
LyricGlyph lyricsGlyph;
BitmapGlyph callerScratch; // single-threaded fallback buffer for legacy bitmapGlyph() callers

// 8-way set-associative glyph cache protected by cacheMutex. Background worker
// prewarming reads glyph bitmaps using its own local FILE* without holding
// cacheMutex, then inserts them into RAM in microseconds.
constexpr unsigned kWays = 8;
unsigned configuredSets = 64; // 512 glyphs default; 256 sets (2048 glyphs) on extended PSPs
unsigned activeSets = 0;
std::mutex cacheMutex;
std::vector<uint32_t> cacheTags;
std::vector<uint8_t> cacheHand;
std::vector<BitmapGlyph> cacheGlyphs;

struct PrewarmEntry {
    Record record;
    uint32_t cp;
    uint8_t size;
};
std::vector<PrewarmEntry> prewarmQueue;

uint32_t makeTag(uint32_t cp, int size) {
    return (cp << 8) | static_cast<uint32_t>(size & 0xff);
}

size_t setBaseLocked(uint32_t cp, int size) {
    const uint32_t h = (cp * 2654435761u) ^ (static_cast<uint32_t>(size) * 40503u);
    return static_cast<size_t>(((h >> 16) ^ h) & (activeSets - 1)) * kWays;
}

void ensureCacheAllocatedLocked() {
    if (activeSets == configuredSets && !cacheTags.empty()) return;
    activeSets = configuredSets;
    cacheTags.assign(static_cast<size_t>(activeSets) * kWays, 0u);
    cacheHand.assign(activeSets, 0u);
    cacheGlyphs.assign(static_cast<size_t>(activeSets) * kWays, BitmapGlyph{});
}

const BitmapGlyph* findCachedLocked(uint32_t cp, int size) {
    if (!activeSets || size <= 0 || size > 255) return nullptr;
    const uint32_t tag = makeTag(cp, size);
    const size_t base = setBaseLocked(cp, size);
    for (unsigned w = 0; w < kWays; ++w) {
        if (cacheTags[base + w] == tag) return &cacheGlyphs[base + w];
    }
    return nullptr;
}

const BitmapGlyph* storeCachedLocked(uint32_t cp, int size, const Record& record, const unsigned char* alpha) {
    ensureCacheAllocatedLocked();
    const size_t set = setBaseLocked(cp, size) / kWays;
    const size_t base = set * kWays;
    const uint32_t tag = makeTag(cp, size);
    unsigned way = 0;
    bool foundEmpty = false;
    for (unsigned w = 0; w < kWays; ++w) {
        if (cacheTags[base + w] == tag) { way = w; foundEmpty = true; break; }
        if (cacheTags[base + w] == 0 && !foundEmpty) { way = w; foundEmpty = true; }
    }
    if (!foundEmpty) way = cacheHand[set]++ & (kWays - 1);
    const size_t slot = base + way;
    BitmapGlyph& glyph = cacheGlyphs[slot];
    glyph = BitmapGlyph{};
    std::memcpy(glyph.alpha, alpha, sizeof(glyph.alpha));
    glyph.codepoint = cp;
    glyph.size = static_cast<uint8_t>(size);
    glyph.advance = record.advance;
    glyph.width = record.width;
    glyph.height = record.height;
    cacheTags[slot] = tag;
    return &glyph;
}

bool FontIndex::read(uint32_t count) {
    offsets.resize(count);
    advances.resize(count);
    Record batch[128];
    for (uint32_t base = 0; base < count;) {
        const uint32_t length = std::min(count - base, uint32_t{128});
        if (std::fread(batch, sizeof(Record), length, file) != length) return false;
        for (uint32_t i = 0; i < length; ++i) {
            const Record& record = batch[i];
            const uint32_t index = base + i;
            offsets[index] = record.offset;
            advances[index] = record.advance;
            if (!ranges.empty()) {
                auto& range = ranges.back();
                if (record.size < range.size || (record.size == range.size && record.cp < range.last))
                    return false;
                if (record.size == range.size && record.cp - range.last == 1 &&
                    record.width == range.width && record.height == range.height) {
                    range.last = record.cp;
                    continue;
                }
            }
            ranges.push_back({record.cp, record.cp, index, record.size, record.width, record.height});
        }
        base += length;
    }
    ranges.shrink_to_fit();
    return true;
}

bool FontIndex::find(uint32_t cp, int size, Record& record) const {
    const auto found = std::lower_bound(ranges.begin(), ranges.end(), std::make_pair(size, cp),
        [](const GlyphRange& range, const std::pair<int, uint32_t>& key) {
            return range.size < key.first || (range.size == key.first && range.last < key.second);
        });
    if (found == ranges.end() || found->size != size || cp < found->first)
        return false;
    const uint32_t index = found->index + (cp - found->first);
    record = {cp, found->size, advances[index], found->width, found->height, offsets[index]};
    return true;
}

bool FontIndex::open(const char* filename) {
    close();
    path = filename;
    file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    char magic[8];
    uint32_t count = 0;
    if (std::fread(magic, 1, 8, file) == 8 && !std::memcmp(magic, "BMFONT01", 8) &&
        std::fread(&count, 4, 1, file) == 1 && count > 0 && count <= 200000) {
        try {
            if (read(count) && (dataOffset = std::ftell(file)) >= 0) return true;
        } catch (const std::bad_alloc&) {
            // Release any partially built index below.
        }
    }
    close();
    return false;
}

void FontIndex::close() {
    if (file) std::fclose(file);
    file = nullptr;
    path.clear();
    std::vector<uint32_t>{}.swap(offsets);
    std::vector<uint8_t>{}.swap(advances);
    std::vector<GlyphRange>{}.swap(ranges);
}

bool FontIndex::pixels(const Record& record, unsigned char* out, size_t capacity) {
    const size_t bytes = (record.width * record.height + 1) / 2;
    if (bytes > capacity || path.empty()) return false;
    // Sleep can invalidate the storage descriptor. Keep the index and cached
    // glyphs; reopen only the failed handle, with one retry and no wait loop.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!file) file = std::fopen(path.c_str(), "rb");
        if (!file) return false;
        if (!std::fseek(file, dataOffset + record.offset, SEEK_SET) &&
            std::fread(out, 1, bytes, file) == bytes) return true;
        std::fclose(file);
        file = nullptr;
    }
    return false;
}

bool isZeroWidth(uint32_t cp) {
    return (cp >= 0xFE00u && cp <= 0xFE0Fu) ||
           cp == 0xFEFFu ||
           (cp >= 0x1F3FBu && cp <= 0x1F3FFu);
}

uint32_t normalizeCodepoint(uint32_t cp) {
    if (cp >= 0x1D400u && cp <= 0x1D6A3u) {
        const uint32_t offset = (cp - 0x1D400u) % 52u;
        return offset < 26u ? ('A' + offset) : ('a' + offset - 26u);
    }
    if (cp >= 0x1D7CEu && cp <= 0x1D7FFu) {
        return '0' + ((cp - 0x1D7CEu) % 10u);
    }
    switch (cp) {
        case 0x2102u: return 'C';
        case 0x210Au: return 'g';
        case 0x210Bu: case 0x210Cu: case 0x210Du: return 'H';
        case 0x210Eu: return 'h';
        case 0x2110u: case 0x2111u: return 'I';
        case 0x2112u: return 'L';
        case 0x2115u: return 'N';
        case 0x2119u: return 'P';
        case 0x211Au: return 'Q';
        case 0x211Bu: case 0x211Cu: case 0x211Du: return 'R';
        case 0x2124u: case 0x2128u: return 'Z';
        case 0x212Cu: return 'B';
        case 0x212Du: return 'C';
        case 0x212Fu: return 'e';
        case 0x2130u: return 'E';
        case 0x2131u: return 'F';
        case 0x2133u: return 'M';
        case 0x2134u: return 'o';
        default: break;
    }
    return cp;
}

bool bodyRecord(uint32_t cp, int size, Record& record) {
    if (bodyFont.find(cp, size, record)) return true;
    const uint32_t folded = normalizeCodepoint(cp);
    if (folded != cp && bodyFont.find(folded, size, record)) return true;
    return cp != '?' && bodyFont.find('?', size, record);
}
}

void bitmapFontSetCacheSets(unsigned sets) {
    // Convert total 4-way equivalent capacity to 8-way sets (e.g. 512*4 -> 256*8 = 2048 glyphs).
    const unsigned targetGlyphs = sets * 4;
    unsigned pow2 = 32;
    while (pow2 * kWays < targetGlyphs && pow2 < 512) pow2 <<= 1;
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (configuredSets != pow2) {
        configuredSets = pow2;
        activeSets = 0;
    }
}

bool bitmapFontInit(const char* path) {
    bitmapFontShutdown();
    if (!bodyFont.open(path)) return false;
    std::lock_guard<std::mutex> lock(cacheMutex);
    ensureCacheAllocatedLocked();
    return true;
}

void bitmapFontShutdown() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    bodyFont.close();
    activeSets = 0;
    std::vector<uint32_t>{}.swap(cacheTags);
    std::vector<uint8_t>{}.swap(cacheHand);
    std::vector<BitmapGlyph>{}.swap(cacheGlyphs);
    std::vector<PrewarmEntry>{}.swap(prewarmQueue);
}

void bitmapPrewarmBegin() {
    prewarmQueue.clear();
}

void bitmapPrewarmAdd(std::string_view text, int size) {
    if (bodyFont.offsets.empty() || size <= 0 || size > 255) return;
    std::lock_guard<std::mutex> lock(cacheMutex);
    ensureCacheAllocatedLocked();
    const size_t maxBatch = static_cast<size_t>(activeSets) * 6;
    for (size_t pos = 0; pos < text.size() && prewarmQueue.size() < maxBatch;) {
        const uint32_t cp = bitmapNext(text, pos);
        if (cp < 0x20u || isZeroWidth(cp) || pspapp::isButtonIcon(cp)) continue;
        if (findCachedLocked(cp, size)) continue;
        Record record;
        if (bodyRecord(cp, size, record))
            prewarmQueue.push_back({record, cp, static_cast<uint8_t>(size)});
    }
}

void bitmapPrewarmCommit() {
    if (prewarmQueue.empty() || bodyFont.offsets.empty() || bodyFont.path.empty()) {
        prewarmQueue.clear();
        return;
    }
    std::sort(prewarmQueue.begin(), prewarmQueue.end(),
              [](const PrewarmEntry& a, const PrewarmEntry& b) {
                  if (a.record.offset != b.record.offset) return a.record.offset < b.record.offset;
                  if (a.cp != b.cp) return a.cp < b.cp;
                  return a.size < b.size;
              });
    // Use an independent FILE* handle and read into a local vector WITHOUT holding
    // cacheMutex so the 60 Hz UI render thread never waits on Memory Stick I/O.
    struct Loaded {
        Record record;
        uint32_t cp;
        uint8_t size;
        unsigned char alpha[sizeof(BitmapGlyph::alpha)];
    };
    std::vector<Loaded> loaded;
    loaded.reserve(prewarmQueue.size());
    FILE* pf = std::fopen(bodyFont.path.c_str(), "rb");
    if (pf) {
        unsigned char alpha[sizeof(BitmapGlyph::alpha)]{};
        uint32_t lastOffset = ~0u;
        bool haveAlpha = false;
        uint32_t prevCp = ~0u;
        uint8_t prevSize = 0;
        for (const auto& item : prewarmQueue) {
            if (item.cp == prevCp && item.size == prevSize) continue;
            prevCp = item.cp;
            prevSize = item.size;
            if (!haveAlpha || item.record.offset != lastOffset) {
                const size_t bytes = (item.record.width * item.record.height + 1) / 2;
                if (bytes > sizeof(alpha)) continue;
                std::memset(alpha, 0, sizeof(alpha));
                if (std::fseek(pf, bodyFont.dataOffset + item.record.offset, SEEK_SET) != 0 ||
                    std::fread(alpha, 1, bytes, pf) != bytes) continue;
                lastOffset = item.record.offset;
                haveAlpha = true;
            }
            Loaded entry{};
            entry.record = item.record;
            entry.cp = item.cp;
            entry.size = item.size;
            std::memcpy(entry.alpha, alpha, sizeof(alpha));
            loaded.push_back(entry);
        }
        std::fclose(pf);
    }
    prewarmQueue.clear();
    if (!loaded.empty()) {
        std::lock_guard<std::mutex> lock(cacheMutex);
        for (const auto& entry : loaded) {
            if (!findCachedLocked(entry.cp, entry.size))
                storeCachedLocked(entry.cp, entry.size, entry.record, entry.alpha);
        }
    }
}

void bitmapPrewarmAscii() {
    if (bodyFont.offsets.empty()) return;
    bitmapPrewarmBegin();
    char ascii[96]{};
    for (int i = 0; i < 95; ++i) ascii[i] = static_cast<char>(0x20 + i);
    const std::string_view common = "·…—：，。（）【】「」！？万亿推荐热门搜索发现动态消息我的设置视频详情评论合集正在载入刷新返回确认第页条已完继续历史稍后观看底加载登录账号扫码云端收藏热搜无网络错误重试取消打开系统键盘连接内存清理版本更新";
    for (const int sz : {12, 14, 16}) {
        bitmapPrewarmAdd(std::string_view(ascii, 95), sz);
        bitmapPrewarmAdd(common, sz);
    }
    bitmapPrewarmCommit();
}

bool bitmapGlyphCopy(uint32_t cp, int size, BitmapGlyph& out) {
    if (bodyFont.offsets.empty() || size <= 0 || size > 255 || isZeroWidth(cp)) return false;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        ensureCacheAllocatedLocked();
        if (const BitmapGlyph* hit = findCachedLocked(cp, size)) {
            out = *hit;
            return true;
        }
    }
    Record record;
    if (!bodyRecord(cp, size, record)) return false;
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (const BitmapGlyph* hit = findCachedLocked(cp, size)) {
        out = *hit;
        return true;
    }
    unsigned char alpha[sizeof(BitmapGlyph::alpha)]{};
    if (!bodyFont.pixels(record, alpha, sizeof(alpha))) return false;
    out = *storeCachedLocked(cp, size, record, alpha);
    return true;
}

const BitmapGlyph* bitmapGlyph(uint32_t cp, int size) {
    if (!bitmapGlyphCopy(cp, size, callerScratch)) return nullptr;
    return &callerScratch;
}

int bitmapAdvance(uint32_t cp, int size) {
    if (isZeroWidth(cp)) return 0;
    if (pspapp::isButtonIcon(cp)) return bitmapIconWidth(cp, size) + 2;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (const BitmapGlyph* hit = findCachedLocked(cp, size)) return hit->advance;
    }
    Record record;
    return bodyRecord(cp, size, record) ? record.advance : size;
}

int bitmapIconWidth(uint32_t cp, int size) {
    const char* label = pspapp::buttonIconLabel(cp);
    return pspapp::buttonIconWidth(cp, size, label ? pspapp::buttonLabelWidth(bitmapMeasure(label, size)) : 0);
}

const pspapp::ButtonLabelFont* bitmapLabelFont() {
    static const pspapp::ButtonLabelFont font{
        [](const char* text, int size) { return bitmapMeasure(text, size); },
        [](char letter, int size, int* advance, int* width, int* height, uint8_t* alpha) {
            BitmapGlyph glyph;
            if (!bitmapGlyphCopy(static_cast<unsigned char>(letter), size, glyph)) return false;
            *advance = glyph.advance; *width = glyph.width; *height = glyph.height;
            for (int i = 0; i < glyph.width * glyph.height; ++i)
                alpha[i] = static_cast<uint8_t>(((glyph.alpha[i / 2] >> ((i & 1) ? 4 : 0)) & 15) * 17);
            return true;
        }};
    return &font;
}

uint32_t bitmapNext(std::string_view text, size_t& pos) {
    if (pos >= text.size()) return 0;
    const unsigned char first = text[pos++];
    if (first < 0x80) return first;
    int remaining = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc0 ? 1 : 0;
    uint32_t cp = first & (remaining == 3 ? 7 : remaining == 2 ? 15 : 31);
    if (!remaining) return '?';
    while (remaining--) {
        if (pos >= text.size() || (static_cast<unsigned char>(text[pos]) & 0xc0) != 0x80) return '?';
        cp = (cp << 6) | (static_cast<unsigned char>(text[pos++]) & 63);
    }
    return cp;
}

int bitmapMeasure(std::string_view text, int size) {
    int width = 0;
    for (size_t pos = 0; pos < text.size();) {
        width += bitmapAdvance(bitmapNext(text, pos), size);
    }
    return width;
}

bool lyricFontInit(const char* path) { return lyricsFont.open(path); }
void lyricFontShutdown() { lyricsFont.close(); }

const LyricGlyph* lyricGlyph(uint32_t cp) {
    Record record;
    if (!lyricsFont.find(cp, kLyricFontSize, record) ||
        !lyricsFont.pixels(record, lyricsGlyph.alpha, sizeof(lyricsGlyph.alpha))) return nullptr;
    lyricsGlyph.advance = record.advance;
    lyricsGlyph.width = record.width;
    lyricsGlyph.height = record.height;
    return &lyricsGlyph;
}

int lyricAdvance(uint32_t cp) {
    Record record;
    return lyricsFont.find(cp, kLyricFontSize, record) ? record.advance : 0;
}
