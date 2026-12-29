#include <Arduino.h>
#include <SD_MMC.h>
#include <aac.h>
#include <driver/i2s_std.h>
#include <esp_bsp.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/idf_additions.h>
#include <freertos/stream_buffer.h>
#include <mp3dec.h>
#include <scape.h>
#include <stations.h>
#include <synth.h>

#include <algorithm>
#include <atomic>
#include <cmath>

#include "model.h"
#include "services.h"
#include "storage.h"

extern const uint8_t voice_bin_start[] asm("_binary_art_voice_bin_start");
extern const uint8_t scape_bin_start[] asm("_binary_art_scape_bin_start");
extern "C" i2c_master_bus_handle_t bus_handle;  // from lib/board, shared with the touch chip

// Two tasks and one buffer:
//   feeder: Wi-Fi or SD card -> pipe          (recording: pipe -> SD card)
//   player: pipe -> MP3 or AAC -> speaker     (recording: microphone -> pipe)
namespace audio {
namespace {
constexpr int RATE = core::Synth::RATE, BLOCK = 256, NOTE_RATE = RATE / 2;
constexpr gpio_num_t AMP_OFF = GPIO_NUM_1;
constexpr size_t PIPE = 192 * 1024, PREBUFFER = 24 * 1024, PREBUFFER_AAC = 12 * 1024;

enum class Job { None, Mp3, Wav, Record };
struct Order { Job job = Job::None; std::string url; bool file = false; float from = 0; };  // from: seconds, only for a note

i2s_chan_handle_t tx, rx;
i2c_master_dev_handle_t codec;
StreamBufferHandle_t pipe;
SemaphoreHandle_t orderLock;
TaskHandle_t feederTask;
Order order;                             // guarded by orderLock
std::atomic<uint32_t> wanted{0};         // counts orders
std::atomic<uint32_t> flushTo{0}, flushed{0};  // the feeder asks the player to empty the pipe
std::atomic<Job> job{Job::None};         // what the pipe holds now
std::atomic<bool> fed{false};            // nothing more is coming
std::atomic<bool> unplayable{false};     // the player gave up: this is not sound it knows
std::atomic<bool> isAac{false};          // the station said so
std::atomic<bool> recording{false};
std::atomic<uint32_t> touchedAt{0};  // when a finger last came down
std::atomic<float> gain{.2f}, effects{.1f};  // of music and notes; of the device's own sounds
std::atomic<int> toneWanted{-1};
std::atomic<uint32_t> lineWanted{0};  // number + 1, and above that the blocks to wait
std::atomic<bool> ringing{false}, sounding{false}, held{false};  // held: a note is paused
std::atomic<float> begunAt{0};      // where in the note playing started, seconds
std::atomic<uint32_t> played{0};    // blocks of it since
std::atomic<int> scapeWanted{0};
std::atomic<bool> listening{false};
int16_t* ear = nullptr;           // twice HEARD, so that a reader is never overtaken
std::atomic<uint32_t> heardCount{0};
bool ready = false;
#if SIDEDECK_DEV
std::atomic<int> spent{0}, lastRead{0}, lastGot{0}, blocks{0}, step{0}, peakL{0}, peakR{0};
#define STEP(n) step = n
#else
#define STEP(n)
#endif

struct Lock { Lock() { bsp_display_lock(0); } ~Lock() { bsp_display_unlock(); } };

bool reg(uint8_t r, uint8_t v)
{
    const uint8_t b[] = {r, v};
    return i2c_master_transmit(codec, b, 2, 100) == ESP_OK;
}

bool startCodec()
{
    const i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x18, .scl_speed_hz = 400000, .scl_wait_us = 0, .flags = {}};
    if (i2c_master_bus_add_device(bus_handle, &dc, &codec) != ESP_OK) return false;
    // ES8311, slave, 16-bit I2S, MCLK = 256 x rate. Values from Espressif's es8311 driver (Apache-2.0).
    if (!reg(0x00, 0x1F)) return false;
    delay(20);
    static constexpr uint8_t INIT[][2] = {
        {0x00, 0x00}, {0x00, 0x80}, {0x01, 0x3F}, {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10}, {0x05, 0x00}, {0x06, 0x03},
        {0x07, 0x00}, {0x08, 0xFF}, {0x09, 0x0C}, {0x0A, 0x0C}, {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10},
        {0x1C, 0x6A}, {0x37, 0x08}, {0x17, 0xC8}, {0x14, 0x1A}, {0x16, 0x07}, {0x32, 0xBF}};
    for (const auto& r : INIT)
        if (!reg(r[0], r[1])) return false;
    return true;
}

bool startI2s()
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.dma_desc_num = 8;
    cc.dma_frame_num = BLOCK;
    cc.auto_clear = true;  // silence, not a stutter, if the player is late
    if (i2s_new_channel(&cc, &tx, &rx) != ESP_OK) return false;
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = GPIO_NUM_17, .bclk = GPIO_NUM_18, .ws = GPIO_NUM_21, .dout = GPIO_NUM_15, .din = GPIO_NUM_16, .invert_flags = {}}};
    return i2s_channel_init_std_mode(tx, &sc) == ESP_OK && i2s_channel_init_std_mode(rx, &sc) == ESP_OK && i2s_channel_enable(tx) == ESP_OK &&
           i2s_channel_enable(rx) == ESP_OK;
}

// ---- Player ----
class Decoder {
public:
    bool begin()
    {
        mp3_ = MP3InitDecoder();
        in_ = static_cast<uint8_t*>(heap_caps_malloc(IN, MALLOC_CAP_INTERNAL));
        pcm_ = static_cast<int16_t*>(heap_caps_malloc(MAX_NSAMP * MAX_NGRAN * MAX_NCHAN * 2, MALLOC_CAP_INTERNAL));
        return mp3_ && in_ && pcm_;
    }
    void reset() { have_ = frames_ = at_ = 0; frac_ = 0; started_ = false; prev_[0] = prev_[1] = 0; bad_ = 0; dry_ = false; if (aac_) aac_->reset(); }
    bool garbage() const { return bad_ > 200; }

    // Adds up to n stereo frames at RATE. Returns false if there is nothing to play right now.
    bool mix(float* out, int n, Job j)
    {
        if (!started_) {
            if (xStreamBufferBytesAvailable(pipe) < (isAac ? PREBUFFER_AAC : PREBUFFER) && !fed) return false;
            started_ = true;
        }
        bool any = false;
        dry_ = false;
        for (int i = 0; i < n; ++i) {
            while (frac_ >= 1) {
                if (at_ >= frames_ && !(j == Job::Wav ? wav() : isAac ? aac() : decode())) { dry_ = true; return any; }
                for (int c = 0; c < 2; ++c) { prev_[c] = next_[c]; next_[c] = from_[at_ * chans_ + (chans_ == 2 ? c : 0)] / 32768.f; }
                ++at_;
                frac_ -= 1;
            }
            for (int c = 0; c < 2; ++c) out[i * 2 + c] += prev_[c] + (next_[c] - prev_[c]) * frac_;
            frac_ += rate_ / float(RATE);
            any = true;
        }
        return any;
    }
    bool starved() const { return started_ && dry_ && xStreamBufferIsEmpty(pipe); }
    void rebuffer() { started_ = dry_ = false; }

private:
    static constexpr int IN = 4096;
    bool fill()
    {
        if (have_ < IN) have_ += xStreamBufferReceive(pipe, in_ + have_, IN - have_, 0);
        return have_ > 0;
    }
    bool decode()
    {
        for (int tries = 0; tries < 8; ++tries) {
            fill();
            const int sync = have_ > 4 ? MP3FindSyncWord(in_, have_) : -1;
            if (sync < 0) { if (have_ > 4) { drop(have_ - 3); ++bad_; } if (!have_ || xStreamBufferIsEmpty(pipe)) return false; continue; }
            drop(sync);
            uint8_t* p = in_;
            int left = have_;
            const int err = MP3Decode(mp3_, &p, &left, pcm_, 0);
            if (err == ERR_MP3_INDATA_UNDERFLOW) { if (have_ >= IN - 8) drop(1); if (xStreamBufferIsEmpty(pipe)) return false; continue; }
            if (err != ERR_MP3_NONE) { drop(std::max(1, have_ - left)); ++bad_; continue; }
            drop(have_ - left);
            MP3FrameInfo f;
            MP3GetLastFrameInfo(mp3_, &f);
            if (f.nChans < 1 || f.samprate < 8000 || f.outputSamps <= 0) { ++bad_; continue; }
            chans_ = f.nChans; rate_ = f.samprate; frames_ = f.outputSamps / f.nChans; at_ = 0; bad_ = 0; from_ = pcm_;
            return true;
        }
        return false;
    }
    bool aac()
    {
        if (!aac_) {  // the first such station. Kept from then on
            auto* a = static_cast<Aac*>(heap_caps_malloc(sizeof(Aac), MALLOC_CAP_SPIRAM));
            void* memory = heap_caps_aligned_alloc(16, Aac::needs(), MALLOC_CAP_SPIRAM);
            aacPcm_ = static_cast<int16_t*>(heap_caps_malloc(Aac::PCM * sizeof(int16_t), MALLOC_CAP_SPIRAM));
            if (!a || !memory || !aacPcm_) { heap_caps_free(a); heap_caps_free(memory); heap_caps_free(aacPcm_); bad_ = 1000; return false; }
            aac_ = new (a) Aac;
            aac_->begin(memory);
        }
        for (int tries = 0; tries < 8; ++tries) {
            fill();
            int at = 0, n = 0;
            for (; at + 7 <= have_ && !n; ++at) {  // a frame with another behind it, or the start is only a lookalike
                n = Aac::frame(in_ + at, have_ - at);
                if (n && at + n + 7 <= have_ && !Aac::frame(in_ + at + n, have_ - at - n)) n = 0;
                if (n) break;
            }
            drop(at);
            if (!n) { if (at) ++bad_; if (xStreamBufferIsEmpty(pipe)) return false; continue; }
            if (have_ < n + 7) { if (xStreamBufferIsEmpty(pipe)) return false; continue; }
            [[maybe_unused]] const int64_t t = esp_timer_get_time();
            const int got = aac_->decode(in_, n, aacPcm_, rate_);
#if SIDEDECK_DEV
            spent = std::max<int>(spent, esp_timer_get_time() - t);
#endif
            drop(n);
            if (!got) { ++bad_; continue; }
            chans_ = 2; frames_ = got; at_ = 0; bad_ = 0; from_ = aacPcm_;
            return true;
        }
        return false;
    }
    bool wav()
    {
        frames_ = xStreamBufferReceive(pipe, pcm_, 1024, 0) / 2;
        at_ = 0; chans_ = 1; rate_ = NOTE_RATE; from_ = pcm_;
        return frames_ > 0;
    }
    void drop(int n) { n = std::clamp(n, 0, have_); have_ -= n; memmove(in_, in_ + n, have_); }

    HMP3Decoder mp3_ = nullptr;
    uint8_t* in_ = nullptr;
    int16_t *pcm_ = nullptr, *aacPcm_ = nullptr, *from_ = nullptr;
    Aac* aac_ = nullptr;
    int have_ = 0, frames_ = 0, at_ = 0, chans_ = 2, rate_ = RATE, bad_ = 0;
    float prev_[2] = {}, next_[2] = {}, frac_ = 1;
    bool started_ = false, dry_ = false;
};

void captureBlock()
{
    static int16_t raw[BLOCK * 2], out[BLOCK / 2];
    size_t got = 0;
    [[maybe_unused]] const esp_err_t e = i2s_channel_read(rx, raw, sizeof raw, &got, pdMS_TO_TICKS(100));
#if SIDEDECK_DEV
    lastRead = e;
    lastGot = got;
    for (int i = 0; i < static_cast<int>(got / 4); ++i) {
        peakL = std::max<int>(peakL, abs(raw[i * 2]));
        peakR = std::max<int>(peakR, abs(raw[i * 2 + 1]));
    }
#endif
    const int frames = got / 4;
    float sum = 0;
    for (int i = 0; i + 1 < frames; i += 2) {  // average pairs: 44.1 kHz -> 22.05 kHz
        const int v = (raw[i * 2] + raw[i * 2 + 2]) / 2;
        out[i / 2] = v;
        sum += v * v / 1.07e9f;
    }
    if (listening) {
        const uint32_t at = heardCount;
        for (int i = 0; i < frames / 2; ++i) ear[(at + i) % (HEARD * 2)] = out[i];
        heardCount = at + frames / 2;
    } else xStreamBufferSend(pipe, out, frames / 2 * 2, 0);
    model::get().level = std::min(1.f, sqrtf(sum / std::max(1, frames / 2)) * 8);
}

void player(void*)
{
    static float mix[BLOCK * 2];
    static int16_t out[BLOCK * 2];
    Decoder dec;
    core::Synth synth(static_cast<float*>(heap_caps_calloc(core::Synth::ECHO, sizeof(float), MALLOC_CAP_SPIRAM)));
    core::Scape scape(scape_bin_start, esp_random());
    core::Speech speech(voice_bin_start);
    int line = 0, wait = 0;  // the next to be said
    const bool ok = dec.begin();
    float level = 0, ringTime = 0;
    // The amplifier takes 0.2 s to wake, four times as long as a tap: a sound that comes too early would be lost.
    // So a touch wakes it, it stays on while someone is busy with the device, and sounds wait until it is ready.
    constexpr uint32_t WAKING = 200, AFTER_SOUND = 1500, AFTER_TOUCH = 20000;
    uint32_t quietSince = millis(), ampSince = 0;
    bool amp = false;
    auto power = [&](bool on) { if (on != amp) { amp = on; ampSince = millis(); digitalWrite(AMP_OFF, on ? LOW : HIGH); } };
    auto awake = [&] { return amp && millis() - ampSince >= WAKING; };
    for (;;) {
#if SIDEDECK_DEV
        ++blocks;
#endif
        const uint32_t f = flushTo;
        if (f != flushed) {
            xStreamBufferReset(pipe);
            dec.reset();
            played = 0;
            flushed = f;
        }
        if (recording || (listening && !ringing)) {
            sounding = false;
#if SIDEDECK_DEV
            // Test link only: let the microphone hear the speaker, to check both at once.
            if (toneWanted >= 0) power(true);
            if (const int beep = awake() ? toneWanted.exchange(-1) : -1; beep >= 0) synth.start(static_cast<Tone>(beep));
            if (synth.active()) {
                std::fill_n(mix, BLOCK * 2, 0.f);
                synth.mix(mix, BLOCK);
                for (int i = 0; i < BLOCK * 2; ++i) out[i] = static_cast<int16_t>(std::clamp(mix[i] * effects, -1.f, 1.f) * 32000);
                size_t n;
                i2s_channel_write(tx, out, sizeof out, &n, 0);
            }
#else
            power(false);
#endif
            captureBlock();
            continue;
        }
        std::fill_n(mix, BLOCK * 2, 0.f);
        const Job j = job;
        bool sound = false;
        if (ok && (j == Job::Mp3 || (j == Job::Wav && !held))) {
            sound = dec.mix(mix, BLOCK, j);
            if (sound) ++played;
            if (dec.starved() && !fed) dec.rebuffer();  // the network fell behind: wait, then carry on
            if (dec.garbage()) unplayable = true;
            if ((dec.starved() && fed) || dec.garbage()) { job = Job::None; xTaskNotifyGive(feederTask); }
        }
        scape.want(static_cast<core::Scape::Kind>(scapeWanted.load()));
        if (scape.active()) { scape.mix(mix, BLOCK); sound = true; }
        float peak = 0;
        for (float v : mix) peak = std::max(peak, fabsf(v));
        level = std::max(peak, level * .93f);
        model::get().level = std::min(1.f, level);
        if (ringing) for (float& v : mix) v *= .15f;
        if (const uint32_t l = lineWanted.exchange(0)) { line = l & 255; wait = l >> 8; }
        if (line && --wait < 0 && awake()) { speech.start(static_cast<core::Line>(line - 1)); line = 0; }
        const bool talks = speech.playing() || line;
        static float duck = 1;  // music steps back for a voice
        duck += ((speech.playing() ? .3f : 1) - duck) * .04f;
        const float g = gain * duck;
        for (float& v : mix) v *= g;

        const bool waits = toneWanted >= 0 || line || ringing;
        const int t = awake() ? toneWanted.exchange(-1) : -1;
        if (ringing && !synth.playing() && !talks) synth.start(Tone::Ring);
        else if (t >= 0 && !ringing) synth.start(static_cast<Tone>(t));
        ringTime = ringing ? ringTime + BLOCK / float(RATE) : 0;
        // An alarm starts gently, then is always loud enough to wake someone.
        const float fx = effects, tg = ringing ? std::max(fx, std::min(.8f, .08f + ringTime * .03f)) : fx;
        if (speech.playing()) { speech.mix(mix, BLOCK, ringing ? std::max(tg, .2f) : tg); sound = true; }
        if (synth.active()) {
            static float extra[BLOCK * 2];
            std::fill_n(extra, BLOCK * 2, 0.f);
            synth.mix(extra, BLOCK);
            for (int i = 0; i < BLOCK * 2; ++i) mix[i] += extra[i] * tg;
            sound = true;
        }
        sounding = sound;
        if (sound) quietSince = millis();
        const uint32_t touch = touchedAt;
        power(waits || millis() - quietSince < AFTER_SOUND || (touch && fx > 0 && millis() - touch < AFTER_TOUCH));
        for (int i = 0; i < BLOCK * 2; ++i) out[i] = static_cast<int16_t>(std::clamp(mix[i], -1.f, 1.f) * 32000);
        size_t done;
        i2s_channel_write(tx, out, sizeof out, &done, pdMS_TO_TICKS(200));
    }
}

// ---- Feeder ----
bool stale(uint32_t mine) { return mine != wanted; }

void emptyPipe()
{
    const uint32_t f = ++flushTo;
    while (flushed != f) delay(2);
}

bool push(const uint8_t* p, size_t n, uint32_t mine)
{
    while (n && !stale(mine) && !unplayable) {
        const size_t k = xStreamBufferSend(pipe, p, n, pdMS_TO_TICKS(100));
        p += k;
        n -= k;
    }
    return n == 0;
}

void fail(const char* why, uint32_t mine)
{
    Lock l;
    Model& m = model::get();
    if (stale(mine)) return;
    m.soundError = why;
    m.playing = false;
    m.playingNote = -1;
}

void feedFile(const Order& o, uint32_t mine, uint8_t* buf, size_t size)
{
    File f = SD_MMC.open(o.url.c_str());
    if (!f) { fail("That file could not be opened", mine); return; }
    if (o.job == Job::Wav) f.seek(44 + static_cast<uint32_t>(o.from * NOTE_RATE) * 2);
    else {
        uint8_t h[10];  // skip an ID3 tag: its cover art can look like sound
        if (f.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) f.seek(10 + ((h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127)));
        else f.seek(0);
    }
    while (!stale(mine)) {
        const int n = f.read(buf, size);
        if (n <= 0 || !push(buf, n, mine)) break;
    }
    f.close();
}

struct Icy { int every = 0; bool aac = false; };
esp_err_t onHeader(esp_http_client_event_t* e)
{
    if (e->event_id != HTTP_EVENT_ON_HEADER) return ESP_OK;
    auto* icy = static_cast<Icy*>(e->user_data);
    if (!strcasecmp(e->header_key, "icy-metaint")) icy->every = std::max(0, atoi(e->header_value));
    if (!strcasecmp(e->header_key, "Content-Type")) icy->aac = strcasestr(e->header_value, "aac");
    return ESP_OK;
}

void songTitle(const char* meta, uint32_t mine)
{
    const char* a = strstr(meta, "StreamTitle='");
    if (!a) return;
    a += 13;
    const char* b = strstr(a, "';");
    const std::string s = core::songOf(std::string(a, b ? b - a : strlen(a)));
    Lock l;
    if (!stale(mine)) model::get().nowPlaying = s;
}

// Returns true if it ever played, so a drop is worth retrying.
bool feedRadio(const Order& o, uint32_t mine, uint8_t* buf, size_t size)
{
    Icy icy;
    esp_http_client_config_t c = {};
    c.url = o.url.c_str();
    c.user_agent = "Sidedeck/1.0";
    c.timeout_ms = 6000;
    c.buffer_size = 2048;
    c.event_handler = onHeader;
    c.user_data = &icy;
    c.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) return false;
    esp_http_client_set_header(h, "Icy-MetaData", "1");
    int status = 0;
    for (int hop = 0; hop < 4 && !stale(mine); ++hop) {
        if (esp_http_client_open(h, 0) != ESP_OK) break;
        esp_http_client_fetch_headers(h);
        status = esp_http_client_get_status_code(h);
        if (status < 301 || status > 308) break;
        esp_http_client_set_redirection(h);
        esp_http_client_close(h);
    }
    bool played = false;
    if (status == 200) {
        isAac = icy.aac;
        int until = icy.every;
        while (!stale(mine)) {
            const int want = icy.every ? std::min<int>(size, until) : size;
            const int n = esp_http_client_read(h, reinterpret_cast<char*>(buf), want);
            if (n <= 0 || !push(buf, n, mine)) break;
            played = true;
            if (icy.every && (until -= n) == 0) {
                uint8_t len = 0;
                if (esp_http_client_read(h, reinterpret_cast<char*>(&len), 1) != 1) break;
                static char* const meta = static_cast<char*>(heap_caps_malloc(16 * 255 + 1, MALLOC_CAP_SPIRAM));
                if (!meta) break;
                const int k = len ? esp_http_client_read_response(h, meta, len * 16) : 0;
                if (k != len * 16) break;
                meta[k] = 0;
                if (k) songTitle(meta, mine);
                until = icy.every;
            }
        }
    }
    esp_http_client_cleanup(h);
    return played;
}

void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }

void record(uint32_t mine, uint8_t* buf, size_t size)
{
    int next = 1;
    File dir = SD_MMC.open("/notes");
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) next = std::max(next, atoi(f.name()) + 1);
    dir.close();
    char name[48];
    const time_t now = time(nullptr);
    tm p;
    localtime_r(&now, &p);
    int k = snprintf(name, sizeof name, "/notes/%04d ", next);
    if (model::get().timeValid) strftime(name + k, sizeof name - k, "%a %d %b %H.%M.wav", &p);
    else snprintf(name + k, sizeof name - k, "Note %d.wav", next);
    File f = SD_MMC.open(name, FILE_WRITE);
    uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a'};
    put32(h + 24, NOTE_RATE);
    put32(h + 28, NOTE_RATE * 2);
    if (!f || f.write(h, 44) != 44) { Lock l; model::get().recording = false; model::get().soundError = "The SD card could not be written"; return; }
    uint32_t bytes = 0;
    bool good = true;
    recording = true;
    const uint32_t limit = NOTE_RATE * 2 * 60 * 30;  // half an hour
    while (!stale(mine) && good && bytes < limit) {
        const size_t n = xStreamBufferReceive(pipe, buf, size, pdMS_TO_TICKS(100));
        if (n) { good = f.write(buf, n) == n; bytes += n; }
    }
    recording = false;
    for (size_t n; good && (n = xStreamBufferReceive(pipe, buf, size, pdMS_TO_TICKS(30)));) { good = f.write(buf, n) == n; bytes += n; }
    put32(h + 4, bytes + 36);
    put32(h + 40, bytes);
    f.seek(0);
    good &= f.write(h, 44) == 44;
    f.close();
    { Lock l; model::get().recording = false; if (!good) model::get().soundError = "The SD card is full"; }
    storage::scanNotes();
}

void feeder(void*)
{
    constexpr size_t SIZE = 4096;
    auto* buf = static_cast<uint8_t*>(heap_caps_malloc(SIZE, MALLOC_CAP_INTERNAL));
    uint32_t mine = 0;
    for (;;) {
        while (mine == wanted) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        mine = wanted;
        xSemaphoreTake(orderLock, portMAX_DELAY);
        const Order o = order;
        xSemaphoreGive(orderLock);
        STEP(1);
        job = Job::None;
        emptyPipe();
        begunAt = o.from;
        STEP(2);
        if (o.job == Job::None) continue;
        if (o.job == Job::Record) { record(mine, buf, SIZE); continue; }
        fed = unplayable = isAac = false;
        job = o.job;
        if (!o.file) {
            int misses = 0;
            while (!stale(mine) && !unplayable && misses < 5) {
                misses = feedRadio(o, mine, buf, SIZE) ? 0 : misses + 1;
                for (int i = 0; i < 10 * (misses + 1) && !stale(mine) && !unplayable; ++i) delay(100);
            }
            job = Job::None;
            if (!stale(mine)) fail(unplayable ? "This station sends neither MP3 nor AAC" : "This station is not answering", mine);
            continue;
        }
        feedFile(o, mine, buf, SIZE);
        STEP(3);
        fed = true;
        while (!stale(mine) && job != Job::None) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));  // let it finish
        if (stale(mine)) continue;
        STEP(4);
        Lock l;
        STEP(5);
        Model& m = model::get();
        if (stale(mine)) continue;
        if (o.job == Job::Wav || m.songs.empty()) { m.playing = false; m.playingNote = -1; continue; }
        m.track = (m.track + 1) % m.songs.size();
        playTrack();
    }
}

void give(Order o)
{
    xSemaphoreTake(orderLock, portMAX_DELAY);
    order = std::move(o);
    xSemaphoreGive(orderLock);
    ++wanted;
    if (feederTask) xTaskNotifyGive(feederTask);
}
}  // namespace

#if SIDEDECK_DEV
void codecReg(int r, int v)  // v < 0 only reads
{
    if (v >= 0) reg(r, v);
    uint8_t a = r, b = 0;
    const esp_err_t e = i2c_master_transmit_receive(codec, &a, 1, &b, 1, 100);
    Serial.printf("OK reg %02X = %02X (%d)\n", r, b, e);
}

void debug()
{
    Serial.printf("aac=%d slowest frame=%d us\n", (int)isAac, spent.exchange(0));
    Serial.printf("peak L=%d R=%d amp_off=%d\n", peakL.exchange(0), peakR.exchange(0), digitalRead(AMP_OFF));
    Serial.printf("OK job=%d step=%d wanted=%lu flush=%lu/%lu fed=%d bad=%d pipe=%u rec=%d blocks=%d read=%d/%d feeder=%u\n", (int)job.load(), step.load(), wanted.load(),
                  flushed.load(), flushTo.load(), (int)fed, (int)unplayable, (unsigned)xStreamBufferBytesAvailable(pipe), (int)recording, blocks.load(), lastRead.load(), lastGot.load(),
                  (unsigned)uxTaskGetStackHighWaterMark(feederTask));
}
#endif

bool begin()
{
    pinMode(AMP_OFF, OUTPUT);
    digitalWrite(AMP_OFF, HIGH);
    orderLock = xSemaphoreCreateMutex();
    pipe = xStreamBufferCreateWithCaps(PIPE, 1, MALLOC_CAP_SPIRAM);
    ready = pipe && startI2s() && startCodec();
    if (!ready) { model::get().soundError = "Sound is not working"; return false; }
    // Both must outrank gfx's "push" task (5). It keeps this core busy whenever the display lock is free,
    // so a lower task would wait for the lock forever, and block everyone queued behind it.
    xTaskCreatePinnedToCore(feeder, "feeder", 6144, nullptr, 6, &feederTask, 0);  // the most ever used was 2.7 KB
    xTaskCreatePinnedToCore(player, "player", 4096, nullptr, 8, nullptr, 0);
    return true;
}

void playTrack()
{
    Model& m = model::get();
    const auto& list = m.fromSd ? m.songs : m.stations;
    if (!ready || list.empty()) return;
    m.track = std::clamp<int>(m.track, 0, list.size() - 1);
    m.soundError.clear();
    m.nowPlaying.clear();
    m.playingNote = -1;
    if (!m.fromSd && !m.wifi) { m.soundError = "Radio needs Wi-Fi"; m.playing = false; return; }
    scape(0);
    m.playing = true;
    give({Job::Mp3, list[m.track].url, m.fromSd});
}

void stop()
{
    Model& m = model::get();
    if (!ready || (!m.playing && m.playingNote < 0)) return;
    m.playing = false;
    m.playingNote = -1;
    m.nowPlaying.clear();
    give({});
}

bool heard() { return sounding; }
void touched() { touchedAt = std::max<uint32_t>(1, millis()); }

void tone(Tone t)
{
    power::spark(t);
    if (ready && effects > 0) toneWanted = static_cast<int>(t);
}

static bool ask(core::Line l, float after)
{
    if (!ready || effects <= 0) return false;
    lineWanted = (static_cast<uint32_t>(after * RATE / BLOCK) << 8) | (static_cast<uint32_t>(l) + 1);
    return true;
}
bool say(core::Line l, float after) { return model::get().voice && ask(l, after); }

void startUp()
{
    power::spark(Tone::Boot);
    ask(model::get().voice ? core::Line::StartUp : core::Line::StartUpPlain, 0);
}

void powerDown()
{
    // It keeps its supply while the processor sleeps. The way to its lowest power, also from Espressif's es8311 driver
    static constexpr uint8_t OFF[][2] = {{0x32, 0x00}, {0x17, 0x00}, {0x0E, 0xFF}, {0x12, 0x02}, {0x14, 0x00}, {0x0D, 0xFA}, {0x15, 0x00}, {0x02, 0x10},
                                         {0x00, 0x00}, {0x00, 0x1F}, {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0D, 0xFC}, {0x02, 0x00}};
    if (ready) for (const auto& r : OFF) reg(r[0], r[1]);
}

void ring(bool on) { ringing = on; if (!on) toneWanted = static_cast<int>(Tone::Tap); }

void setVolume(int v)
{
    model::get().volume = v;
    gain = v * v / 10000.f;  // ears hear loudness on a curve
}

void setEffects(int v)
{
    model::get().effects = v;
    effects = v * v / 10000.f;
}

void startRecording()
{
    Model& m = model::get();
    if (!ready || !m.sd || m.recording) return;
    m.playing = false;
    m.playingNote = -1;
    scape(0);
    m.recording = true;
    m.soundError.clear();
    m.recStart = millis();
    give({Job::Record, "", true});
}

void stopRecording() { if (model::get().recording) give({}); }

void playNote(int i)
{
    Model& m = model::get();
    if (!ready || i < 0 || i >= static_cast<int>(m.notes.size())) return;
    scape(0);
    m.playing = false;
    m.playingNote = i;
    holdNote(false);
    give({Job::Wav, m.notes[i].path, true});
}

void holdNote(bool on) { model::get().noteHeld = held = on; }

void seekNote(float s)
{
    const Model& m = model::get();
    if (m.playingNote < 0 || m.playingNote >= static_cast<int>(m.notes.size())) return;
    const Note& n = m.notes[m.playingNote];
    s = std::clamp(s, 0.f, std::max(0.f, n.seconds - .2f));
    begunAt = s;  // shown at once
    played = 0;
    give({Job::Wav, n.path, true, s});
}

float noteAt() { return begunAt + played * (BLOCK / float(RATE)); }

void scape(int kind)
{
    if (kind) stop();
    model::get().scape = ready ? kind : 0;
    scapeWanted = model::get().scape;
}

void listen(bool on)
{
    if (!ready || on == listening) return;
    if (on) {
        stop();
        scape(0);
        if (!ear) ear = static_cast<int16_t*>(heap_caps_malloc(HEARD * 2 * sizeof *ear, MALLOC_CAP_SPIRAM));
        if (!ear) return;
        heardCount = 0;
    } else memset(ear, 0, HEARD * 2 * sizeof *ear);
    listening = on;
}

bool latest(int16_t* out, int n)
{
    const uint32_t end = heardCount;
    if (!listening || n > HEARD || end < static_cast<uint32_t>(n)) return false;
    for (int i = 0; i < n; ++i) out[i] = ear[(end - n + i) % (HEARD * 2)];
    return true;
}

void deleteNote(int i)
{
    Model& m = model::get();
    if (i < 0 || i >= static_cast<int>(m.notes.size())) return;
    if (m.playingNote >= 0) stop();
    SD_MMC.remove(m.notes[i].path.c_str());
    m.notes.erase(m.notes.begin() + i);
}
}  // namespace audio
