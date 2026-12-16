// JAudio2's DSP micro-code (the Super Mario Galaxy games), mixed on the CPU.
//
// Ported from mpolizel/SMG2WiiRecomp's runtime/jaudio.cpp (MIT, patches/wiikit-smg2.patch); its comment below
// says how the protocol and the mixing were read. Only the host side changed: guest memory through the
// runtime's Memory, logs through RT_LOGF, and the entry points in jaudio_dsp.h for AxDspHle (ax_mix.cpp).
// The mixing itself is kept as written there so the two can be compared.
//
// From the original:
//
// Nintendo's EAD games do not use the SDK's AX: JSystem brings a micro-code
// of its own, with 64 voices in a table in main memory. Protocol, read from
// the driver's side (JAudio2's dsptask, dspproc, JASDSPInterface and
// JASAudioThread in the SMGCommunity decompilations, CC0):
//
//   boot      interrupt mail 0xDCD10000, then 0xF3551111, the "first mail"
//   commands  a mail with the number of words (0 counts as 1), then the words:
//     81xx     the tables: voices (0x180 bytes each), resampling filters,
//              ADPCM coefficients, effect lines
//     8Exx     the base of the sample memory
//     82nnllll a frame of n subframes of 80 samples at mixer level l (4096 =
//              1), its left and right buffers
//     000g mmmm (count 0) the driver has updated voices 16g..16g+15; m is the
//              map of the active ones. After g = 3 the DSP mixes a subframe
//   replies   interrupt mail 0xDCD10004, then 0xF355xxxx: the high half of a
//             finished command 81 or 8E, or 0xFFnn after each subframe
//
// The mixing is written from a disassembly of Super Mario Galaxy 2's
// micro-code (tools/dspdis.py in the project that uses this), and keeps its
// data memory `d`, at its addresses, since the voices and the effect lines
// name their buses by them:
//
//   000 resampling filters (64 phases of 4), 100 waves, 200 a quarter sine,
//   300 ADPCM coefficients, 3A8 the effect lines' parameters, 400 the voice
//   in work, 520 the voice's 80 samples, 580 its source
//   D00 D60  front left, right          F40 CA0  back left, right
//   DC0 E20 E80 EE0  the effect lines: 8 samples of history, then 80
//   BE0 C40  the back channels' part for the effects
//   9A0  centre     FA0  the right alone, inverted
//
// Not done: the voices that read PCM from main memory (formats 32, 33), the
// four-channel output, and the bus A00 (a sweeping delay no bus number names).
#include "jaudio_dsp.h"

#include "memory.h"
#include "runtime_log.h"

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// The host side the original took from wiikit's rt.h. All of it runs on the guest thread (inside
// DSPSendMailToDSP), so Memory's checked accessors are safe here.
uint16_t ld16(uint32_t addr) { return Memory::Read16(addr); }
void st16(uint32_t addr, uint16_t value) { Memory::Write16(addr, value); }
const uint8_t* host(uint32_t addr) { return Memory::GetPointer(addr, 1); }
void rt_log(const char* format, ...) {
    char line[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    RT_LOGF(RT_TAG_AUDIO, "%s\n", line);
}

} // namespace
namespace {

constexpr int kVoices = 64, N = 80;                  // N: a subframe's samples
constexpr uint32_t kVoiceSize = 0x180;

void (*send_mail)(uint32_t mail, bool irq) = nullptr;
uint32_t words[8];
int want = 0, have = 0;                              // words of the command being received
uint32_t voices = 0, fx_table = 0, samples = 0;      // guest addresses
uint32_t out[2];
int subframes = 0, done = 0;                         // of the current frame
int32_t level = 0;
int16_t d[0x1000];
uint16_t fx_at[4];                                   // each effect line's block in its ring
uint32_t mixed_subframes = 0;                        // since boot: the logs' clock (80 samples each)

enum : int {                                         // d: a voice's words (JASDsp::TChannel, offset / 2)
    V = 0x400,
    ACTIVE = V, FINISHED = V + 1, PITCH = V + 2, START = V + 4, LOOPING = V + 5, PAUSE = V + 6, DELAY = V + 7,
    BUS = V + 8,                                     // 6 of: bus, target volume, volume, delay
    PAN = V + 0x28, FXMIX = V + 0x29, VOLUME = V + 0x2A, TARGET = V + 0x2B, AUTO = V + 0x2C,
    FRAC = V + 0x30, KEPT = V + 0x32, LAST = V + 0x33,
    POS = V + 0x34, ADDR = V + 0x38, LEFT = V + 0x3A,                  // 32 bits each
    RESAMPLED = V + 0x3C, FIR_PAST = V + 0x40, IIR_PAST = V + 0x54, BLOCK = V + 0x58, Y2 = V + 0x66, Y1 = V + 0x67,
    DELAYED = V + 0x77,                              // the last of them, backwards
    FORMAT = V + 0x80, LOOP = V + 0x81, LOOP_Y1 = V + 0x82, LOOP_Y2 = V + 0x83, FILTER = V + 0x84, STOP = V + 0x85,
    LOOP_START = V + 0x88, END = V + 0x8A, BASE = V + 0x8C,            // 32 bits each
    FIR = V + 0x90, IIR = V + 0xA4,
    VOICE = 0x520, SOURCE = 0x580,
};

uint16_t u(int a) { return (uint16_t)d[a]; }
uint32_t get32(int a) { return (uint32_t)u(a) << 16 | u(a + 1); }
void put32(int a, uint32_t v) { d[a] = (int16_t)(v >> 16); d[a + 1] = (int16_t)v; }
int16_t sat(int64_t v) { return (int16_t)std::clamp<int64_t>(v, -32768, 32767); }
int16_t q15(int64_t v) { return sat((v + 0x4000) >> 15); }             // rounded

void fetch(int a, uint32_t from, int n) { for (int i = 0; i < n; ++i) d[a + i] = (int16_t)ld16(from + 2 * i); }
void store(uint32_t to, int a, int n) { for (int i = 0; i < n; ++i) st16(to + 2 * i, (uint16_t)d[a + i]); }

void reply(uint32_t what) {
    send_mail(0xDCD10004, true);
    send_mail(0xF3550000u | (what & 0xFFFF), false);
}

void mix(int from, int to, int32_t gain, int n = N) {                  // gain: 0x8000 = 1
    for (int i = 0; i < n; ++i) d[to + i] = sat(d[to + i] + (int64_t)q15((int64_t)d[from + i] * gain));
}

void fir(int a, const int16_t* c, int taps) {        // in place: a's samples are those ahead
    for (int i = 0; i < N; ++i) {
        int64_t s = 0;
        for (int k = 0; k < taps; ++k) s += (int64_t)d[a + i + k] * c[k];
        d[a + i] = q15(s);
    }
}

// ---- a voice's source --------------------------------------------------------------------------
const uint8_t* sample_ptr(uint32_t at, uint32_t n) {
    static const uint8_t silence[32] = {};
    uint32_t a = samples + at;
    if (at < 0x04000000 && (a >= 0x90000000u && a + n <= 0x94000000u)) return host(a);
    if (a >= 0x80000000u && a + n <= 0x81800000u) return host(a);
    return silence;
}

// Blocks of 16 samples: a byte of scale and predictor, then 4 (format 9) or
// 2 (format 5) bits a sample.
int decode(int blocks, int to) {
    int format = d[FORMAT], bits = format == 5 ? 2 : 4;
    uint32_t addr = get32(ADDR);
    int32_t y1 = d[Y1], y2 = d[Y2];
    for (; blocks > 0; --blocks, addr += (uint32_t)format) {
        const uint8_t* b = sample_ptr(addr, 9);
        int scale = b[0] >> 4;
        const int16_t* c = &d[0x300 + 2 * (b[0] & 15)];
        for (int i = 0; i < 16; ++i) {
            int32_t v = (int16_t)(uint16_t)((uint32_t)b[1 + i * bits / 8] << (8 + i * bits % 8) & (0xFFFF0000u >> bits));
            int32_t y = sat(((((int64_t)v << scale) >> 1) + c[0] * (int64_t)y1 + c[1] * (int64_t)y2) >> 11);
            d[to++] = (int16_t)y;
            y2 = y1;
            y1 = y;
        }
    }
    put32(ADDR, addr);
    d[Y1] = (int16_t)y1;
    d[Y2] = (int16_t)y2;
    return to;
}

// LEFT is the samples up to the end but for the KEPT ones, decoded with the
// last block and not used yet: the driver's music streamer reads (and edits)
// both, and ADDR.
void read_adpcm(int need, int to) {
    if (d[START]) {
        d[KEPT] = d[Y1] = d[Y2] = 0;
        put32(LEFT, get32(END));
        put32(ADDR, get32(BASE));
    }
    while (!d[FINISHED]) {
        int kept = std::min<int>(d[KEPT], need);
        std::copy_n(&d[BLOCK + 16 - d[KEPT]], std::max(kept, 0), &d[to]);
        to += kept;
        need -= kept;
        d[KEPT] = (int16_t)(d[KEPT] - kept);
        if (need <= 0) return;
        int64_t left = get32(LEFT);
        if (left >= need) {
            int blocks = (need + 15) / 16;
            int16_t last[16];
            std::copy_n(decode(blocks, to) - 16 + d, 16, last);
            int64_t after = left - blocks * 16;
            d[KEPT] = (int16_t)((after >= 0 ? blocks * 16 : left) - need);
            put32(LEFT, (uint32_t)std::max<int64_t>(after, 0));
            int end = after < 0 ? (int)(get32(END) & 15) : 0;          // the sample ends inside the block
            std::copy_n(last, end ? end : 16, &d[BLOCK + (end ? 16 - end : 0)]);
            return;
        }
        if (left > 0) {
            decode((int)(left + 15) / 16, to);
            to += (int)left;
            need -= (int)left;
            put32(LEFT, 0);
        }
        uint32_t start = get32(LOOP_START);
        if (!d[LOOP] || start >= get32(END)) { d[FINISHED] = 1; break; }
        put32(ADDR, get32(BASE) + start / 16 * u(FORMAT));
        d[Y1] = d[LOOP_Y1];
        d[Y2] = d[LOOP_Y2];
        decode(1, BLOCK);
        int64_t rest = (int64_t)get32(END) - start;
        d[KEPT] = (int16_t)(16 - (start & 15));
        put32(LEFT, (uint32_t)std::max<int64_t>(rest - d[KEPT], 0));
    }
    std::fill_n(&d[to], need, (int16_t)0);
}

void pcm_seek() {
    uint32_t pos = get32(POS);
    put32(LEFT, get32(END) > pos ? get32(END) - pos : 0);
    put32(ADDR, get32(BASE) + pos * (u(FORMAT) / 8));
    d[LOOPING] = 0;
}
void read_pcm(int need, int to) {
    uint32_t size = u(FORMAT) / 8;
    if (d[START]) pcm_seek();
    while (!d[FINISHED]) {
        if (d[LOOPING]) {
            if (!d[LOOP] || get32(LOOP_START) >= get32(END)) { d[FINISHED] = 1; break; }
            put32(POS, get32(LOOP_START));
            pcm_seek();
        }
        uint32_t left = get32(LEFT), n = std::min<uint32_t>(left, (uint32_t)need), addr = get32(ADDR);
        for (uint32_t i = 0; i < n; ++i) {
            const uint8_t* b = sample_ptr(addr + i * size, size);
            d[to++] = (int16_t)(size == 1 ? b[0] << 8 : b[0] << 8 | b[1]);
        }
        need -= (int)n;
        put32(ADDR, addr + n * size);
        put32(LEFT, left - n);
        if (left == n) d[LOOPING] = 1;
        if (need <= 0) return;
    }
    std::fill_n(&d[to], need, (int16_t)0);
}

void resample() {                                    // SOURCE -> VOICE
    int at = SOURCE - 4;
    std::copy_n(&d[RESAMPLED], 4, &d[at]);
    uint32_t pos = (uint32_t)u(FRAC) << 4, step = (uint32_t)u(PITCH) << 4;
    for (int i = 0; i < N; ++i, pos += step) {
        const int16_t* x = &d[at + (pos >> 16)];
        if (step >= 4u << 16) { d[VOICE + i] = x[0]; continue; }
        const int16_t* c = &d[pos >> 8 & 0xFC];
        d[VOICE + i] = q15((int64_t)x[0] * c[0] + (int64_t)x[1] * c[1] + (int64_t)x[2] * c[2] + (int64_t)x[3] * c[3]);
    }
    d[LAST] = d[VOICE + N - 1];
    d[FRAC] = (int16_t)(pos >> 4 & 0xFFF);
    std::copy_n(&d[at + (pos >> 16)], 4, &d[RESAMPLED]);
}

void oscillator(int wave) {
    static uint32_t noise = 0x2545F491;
    uint32_t pos = u(FRAC), step = u(PITCH);
    int shift = wave == 0 || wave == 2 ? 1 : wave == 3 ? 2 : wave == 1 ? 0 : 6;
    pos <<= shift;
    step = wave == 1 ? step >> 1 : step << (shift - 1);
    for (int i = 0; i < N; ++i, pos += step) {
        int16_t& o = d[VOICE + i];
        switch (wave) {
        case 0: case 2: o = pos >> 16 & 1 ? -0x4000 : 0x4000; break;   // square
        case 3: o = pos >> 16 & 3 ? -0x4000 : 0x4000; break;           // pulse, a quarter
        case 1: o = (int16_t)pos; break;                               // saw
        case 4: o = d[0x140 + (pos >> 16 & 63)]; break;
        case 6: o = d[PITCH]; break;
        case 7: case 10: o = d[0x100 + (pos >> 16 & 63)]; break;
        case 11: case 12: noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5; o = (int16_t)noise >> 1; break;
        default: o = 0;
        }
    }
    d[FRAC] = (int16_t)(pos >> shift);
}

// ---- its volumes -------------------------------------------------------------------------------
// The volume moves by a step every 2 samples over the first 64. 0x10000 = 1.
void add(int from, int bus, int32_t volume, int32_t change) {
    if (!volume && !change) return;
    int64_t v = (int64_t)volume << 16, step = ((int64_t)change << 16) >> 5;
    for (int i = 0; i < N; ++i) {
        d[bus + i] = sat(d[bus + i] + ((int64_t)d[from + i] * (int16_t)(v >> 16) >> 16));
        if ((i & 1) && i < 64) v += step;
    }
}

bool bus_ok(int b) { return b >= 0x900 && b + N <= 0x1000; }

void mix_buses(int from) {                           // 6 buses with a volume each
    int n = std::clamp<int>(d[DELAY], 0, 0x20);
    for (int i = 0; i < n; ++i) d[from - 1 - i] = d[DELAYED - i];
    if (d[STOP]) {                                   // fades by halves, then ends
        int sum = 0;
        for (int b = BUS; b < BUS + 24; b += 4) sum += d[b + 1] = (int16_t)(u(b + 2) >> 1);
        if (!sum) d[FINISHED] = 1;
    }
    // TWOXY_JAUDIO_VOICES: the first voice that sends to the bus A00, which nothing mixes into the output yet.
    static const bool dbg = std::getenv("TWOXY_JAUDIO_VOICES") != nullptr;
    static bool told_a00 = false;
    for (int b = BUS; b < BUS + 24; b += 4) {
        if (dbg && !told_a00 && u(b) == 0xA00 && (d[b + 1] || d[b + 2])) {
            told_a00 = true;
            rt_log("jaudio: a voice sends to the bus A00 (volume %04X), subframe %u", u(b + 1), mixed_subframes);
        }
        int delay = d[b + 3] & 0xFF, goal = u(b + 3) >> 8;
        if (delay != goal) d[b + 3] = (int16_t)(d[b + 3] + (goal > delay ? 1 : -1));
        if (bus_ok(u(b)) && delay <= 0x20) add(from - delay, u(b), d[b + 2], d[b + 1] - d[b + 2]);
        d[b + 2] = d[b + 1];
    }
    for (int i = 0; i < n; ++i) d[DELAYED - i] = d[from + N - 1 - i];
}

void mix_auto(int from) {                            // a volume, a place around and a part for the effects
    if (d[STOP]) {
        d[TARGET] = (int16_t)(u(VOLUME) >> 1);
        if (!d[TARGET]) d[FINISHED] = 1;
    }
    auto sine = [](int i) { return (int32_t)d[0x200 + i]; };
    int pan = u(PAN) >> 8 & 0x7F, back = u(PAN) & 0x7F;
    int32_t right = sine(pan), left = sine(pan ^ 0x7F), rear = sine(back), front = sine(back ^ 0x7F);
    int32_t place[4] = {left * front >> 15, right * front >> 15, left * rear >> 15, right * rear >> 15};
    static const int dry[4] = {0xD00, 0xD60, 0xF40, 0xCA0}, wet[4] = {0xE80, 0xEE0, 0xBE0, 0xC40};
    int32_t volume = d[VOLUME], change = d[TARGET] - d[VOLUME], fx = d[FXMIX];
    for (int i = 0; i < 4; ++i) {
        int32_t v = place[i] * volume >> 15, c = place[i] * change >> 15;
        add(from, dry[i], v, c);
        add(from, wet[i], v * fx >> 15, c * fx >> 15);
    }
    d[VOLUME] = d[TARGET];
}

void voice(int index) {
    uint32_t v = voices + (uint32_t)index * kVoiceSize;
    if (!ld16(v) || ld16(v + 2)) return;             // not active, or finished and not collected yet
    fetch(V, v, kVoiceSize / 2);
    // TWOXY_JAUDIO_VOICES: each voice as it starts and ends, at the subframe (80 samples) it happens in.
    static const bool dbg = std::getenv("TWOXY_JAUDIO_VOICES") != nullptr;
    if (dbg && d[START])
        rt_log("jaudio: voice %2d: format %u, base %08X, %u samples, loop %u from %u, pitch %04X, subframe %u", index,
               u(FORMAT), get32(BASE), get32(END), u(LOOP), get32(LOOP_START), u(PITCH), mixed_subframes);
    const bool was_finished = d[FINISHED] != 0;
    int format = d[FORMAT];
    if (d[PAUSE]) {
        std::fill_n(&d[VOICE], N, d[LAST]);
    } else if (format == 9 || format == 5 || format == 8 || format == 16) {
        int need = (int)((u(FRAC) + (uint32_t)u(PITCH) * N) >> 12);
        if (format == 9 || format == 5) read_adpcm(need, SOURCE);
        else read_pcm(need, SOURCE);
        resample();
    } else {
        static bool told = false;
        if (format >= 32 && !told) { told = true; rt_log("jaudio: voices of format %d are silent", format); }
        oscillator(format);
    }

    int from = VOICE;
    if (int taps = d[FILTER] & 0x1F) {
        from -= taps;
        std::copy_n(&d[FIR_PAST], taps, &d[from]);
        fir(from, &d[FIR], taps);
        std::copy_n(&d[from + N], taps, &d[FIR_PAST]);
    }
    if ((d[FILTER] & 0x20) && (d[IIR] != 0x7FFF || d[IIR + 1] || d[IIR + 2] || d[IIR + 3])) {
        int16_t x1 = d[IIR_PAST], x2 = d[IIR_PAST + 1], y1 = d[IIR_PAST + 2], y2 = d[IIR_PAST + 3];
        for (int i = from; i < from + N; ++i) {
            int16_t y = sat(((int64_t)d[IIR] * x1 + (int64_t)d[IIR + 1] * x2 + (int64_t)d[IIR + 2] * y1 + (int64_t)d[IIR + 3] * y2) >> 15);
            x2 = x1; x1 = d[i];
            y2 = y1; y1 = y;
            d[i] = y;
        }
        d[IIR_PAST] = x1; d[IIR_PAST + 1] = x2; d[IIR_PAST + 2] = y1; d[IIR_PAST + 3] = y2;
    }
    if (d[AUTO]) mix_auto(from);
    else mix_buses(from);
    if (!d[PAUSE]) d[START] = 0;
    if (dbg && d[FINISHED] && !was_finished)
        rt_log("jaudio: voice %2d: finished, %u samples left, subframe %u", index, get32(LEFT), mixed_subframes);
    store(v, V, 0x80);                               // what follows is the driver's alone
}

// ---- the effect lines --------------------------------------------------------------------------
// Each is a ring of blocks in main memory: what comes out is filtered, then
// sent to two buses, usually a front channel and the other line of its pair.
constexpr int kLine = 0xDC0, kLineSize = 0x60;
int fx_param(int line, int i) { return 0x3A8 + 16 * line + i; }

void fx_begin() {
    for (int l = 0; l < 4; ++l) {
        int b = kLine + l * kLineSize;
        std::copy_n(&d[b + N], 8, &d[b]);
        std::fill_n(&d[b + 8], N, (int16_t)0);
    }
    for (int l = 0; l < 4; ++l) {
        int b = kLine + l * kLineSize, on = u(fx_param(l, 0));
        uint32_t ring = get32(fx_param(l, 2));
        if (!on || !ring) continue;
        fetch(SOURCE, ring + fx_at[l] * N * 2u, N);
        mix(SOURCE, b + 8, 0x7FFF);
        if (on & 1) fir(b, &d[fx_param(l, 8)], 8);
        for (int s = 4; s <= 6; s += 2)
            if (bus_ok(u(fx_param(l, s)))) mix(b, u(fx_param(l, s)), d[fx_param(l, s + 1)]);
        if (on & 2) fir(b, &d[fx_param(l, 8)], 8);
    }
    mix(0xBE0, 0xE80, 0x7FFF);                       // the back channels' part; the right one 40 samples late
    mix(0xBE0, 0xEE0, -0x47E0);
    mix(0xC68, 0xE80, -0x47E0, 40);
    mix(0xC68, 0xEE0, 0x7FFF, 40);
    std::fill_n(&d[0xBE0], N, (int16_t)0);
    std::fill_n(&d[0xC40], N, (int16_t)0);
}
void fx_end() {
    mix(0xC40, 0xEA8, -0x47E0, 40);
    mix(0xC40, 0xF08, 0x7FFF, 40);
    for (int l = 0; l < 4; ++l) {
        uint32_t ring = get32(fx_param(l, 2));
        if (!d[fx_param(l, 0)] || !ring) continue;
        store(ring + fx_at[l] * N * 2u, kLine + l * kLineSize, N);
        if (++fx_at[l] >= u(fx_param(l, 1))) fx_at[l] = 0;
    }
}

void subframe() {
    if (done >= subframes) return;
    std::fill_n(&d[0xD00], N, (int16_t)0);
    std::fill_n(&d[0xD60], N, (int16_t)0);
    // the back channels of the last subframe, encoded into the front ones
    static const struct { int from; int32_t left, right; } back[2] = {{0xF40, 0x7FFF, -0x47E0}, {0xCA0, 0x47E0, -0x7FFF}};
    for (auto& b : back) {
        std::fill_n(&d[0xB00], N, (int16_t)0);
        mix(b.from, 0xB00, 0x6784);
        mix(0xB00, 0xD00, b.left);
        mix(0xB00, 0xD60, b.right);
    }
    for (int b : {0xCA0, 0xF40, 0xFA0, 0x9A0}) std::fill_n(&d[b], N, (int16_t)0);
    fx_begin();
    if (voices)
        for (int i = 0; i < kVoices; ++i) voice(i);
    mix(0x9A0, 0xD00, 0x5A82);
    mix(0x9A0, 0xD60, 0x5A82);
    mix(0xFA0, 0xD60, -0x8000);
    for (int c = 0; c < 2; ++c) {
        int b = c ? 0xD60 : 0xD00;
        for (int i = 0; i < N; ++i) d[b + i] = sat((int64_t)d[b + i] * level >> 12);
        if (out[c]) store(out[c] + (uint32_t)done * N * 2, b, N);
    }
    fx_end();
    ++done;
    ++mixed_subframes;
    reply(0xFF00u | (uint32_t)(subframes - done));
}

void command() {
    switch (words[0] >> 24 & 0x7F) {                 // bit 31 is the mailbox's own
    case 0x01:
        voices = words[1];
        fetch(0x000, words[2], 0x280);
        fetch(0x300, words[3], 0x20);
        fx_table = words[4];
        reply(words[0] >> 16);
        break;
    case 0x0E: samples = words[1] | 0x80000000u; reply(words[0] >> 16); break;
    case 0x02:
        subframes = words[0] >> 16 & 0xFF;
        level = words[0] & 0xFFFF;
        done = 0;
        out[0] = words[1];
        out[1] = words[2];
        if (fx_table) fetch(fx_param(0, 0), fx_table, 0x40);
        break;
    case 0x00:
        if ((words[0] >> 16 & 0xFF) == 3) subframe();
        break;
    default: rt_log("jaudio: command %08X", words[0]);
    }
}

}  // namespace

bool JAudioDsp::IsUcode(uint32_t code, uint32_t bytes) {
    for (uint32_t i = 0; i + 1 < bytes && bytes < 0x4000; i += 2)
        if (ld16(code + i) == 0xF355) return true;   // the high half of its replies
    return false;
}

void JAudioDsp::Start(void (*s)(uint32_t, bool)) {
    send_mail = s;
    want = have = subframes = done = 0;
    voices = fx_table = samples = 0;
    std::memset(d, 0, sizeof d);
    send_mail(0xDCD10000, true);
    send_mail(0xF3551111, false);
}

void JAudioDsp::Receive(uint32_t m) {
    if (!want) {
        want = (int)(m & 0x7FFFFFFF);
        if (want == 0) want = 1;
        if (want > 8) { rt_log("jaudio: a command of %d words", want); want = 0; }
        have = 0;
        return;
    }
    words[have++] = m;
    if (have == want) { want = 0; command(); }
}

uint32_t JAudioDsp::MixedSubframes() {
    return mixed_subframes;
}
