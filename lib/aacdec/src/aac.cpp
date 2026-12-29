#include "aac.h"

#include <cstring>

#include "pvmp4audiodecoder_api.h"

using Config = tPVMP4AudioDecoderExternal;

size_t Aac::needs() { return PVMP4AudioDecoderGetMemRequirements(); }

int Aac::frame(const uint8_t* p, size_t n)
{
    // Layer 0, AAC-LC, a sampling rate that exists, one or two channels, and one block: all a radio station needs
    if (n < 7 || p[0] != 0xFF || (p[1] & 0xF6) != 0xF0 || p[2] >> 6 != 1 || (p[2] >> 2 & 15) > 11 || p[6] & 3) return 0;
    const int channels = (p[2] & 1) << 2 | p[3] >> 6, length = (p[3] & 3) << 11 | p[4] << 3 | p[5] >> 5;
    return channels >= 1 && channels <= 2 && length > (p[1] & 1 ? 7 : 9) + 1 && length <= BIGGEST ? length : 0;
}

bool Aac::begin(void* memory)
{
    static_assert(sizeof(Config) <= sizeof config_);
    memory_ = memory;
    rate_ = -1;
    return memory;
}

int Aac::decode(const uint8_t* p, int n, int16_t* pcm, int& hertz)
{
    if (!memory_ || n < 7 || frame(p, n) != n) return 0;
    auto* c = reinterpret_cast<Config*>(config_);
    const int rate = p[2] >> 2 & 15, channels = (p[2] & 1) << 2 | p[3] >> 6, head = p[1] & 1 ? 7 : 9;
    if (rate != rate_ || channels != channels_) {  // a new station, or it changed its mind
        rate_ = rate;
        channels_ = channels;
        memset(c, 0, sizeof *c);
        memset(memory_, 0, needs());
        c->outputFormat = OUTPUTFORMAT_16PCM_INTERLEAVED;
        c->aacPlusEnabled = true;
        c->desiredChannels = 2;
        works_ = PVMP4AudioDecoderInitLibrary(c, memory_) == MP4AUDEC_SUCCESS;
        const int about = 2 << 11 | rate << 7 | channels << 3;  // what a file would say at its start: AAC-LC, rate, channels
        in_[0] = about >> 8;
        in_[1] = about & 255;
        memset(in_ + 2, 0, 16);
        c->pInputBuffer = in_;
        c->inputBufferCurrentLength = 2;
        works_ = works_ && PVMP4AudioDecoderConfig(c, memory_) == MP4AUDEC_SUCCESS;
    }
    if (!works_) return 0;
    memcpy(in_, p + head, n - head);
    memset(in_ + n - head, 0, 16);  // it may look a little too far
    c->pInputBuffer = in_;
    c->inputBufferCurrentLength = n - head;
    c->inputBufferMaxLength = c->inputBufferUsedLength = c->remainderBits = 0;
    c->pOutputBuffer = pcm;
    c->pOutputBuffer_plus = pcm + 2048;
    c->repositionFlag = false;
    if (PVMP4AudioDecodeFrame(c, memory_) != MP4AUDEC_SUCCESS) return 0;
    hertz = c->samplingRate;
    const int frames = c->frameLength * (c->aacPlusUpsamplingFactor == 2 ? 2 : 1);
    return hertz >= 8000 && hertz <= 96000 && frames > 0 && frames <= PCM / 2 ? frames : 0;
}
