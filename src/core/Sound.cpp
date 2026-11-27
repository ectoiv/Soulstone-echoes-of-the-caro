#include "Sound.h"

#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio {

namespace {

constexpr int SAMPLE_RATE = 22050;
constexpr double PI = 3.14159265358979323846;

std::vector<uint8_t> buildWavFromSamples(const std::vector<int16_t>& samples) {
    uint32_t dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    uint32_t chunkSize = 36 + dataBytes;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 1;
    uint32_t sampleRate = SAMPLE_RATE;
    uint32_t byteRate = SAMPLE_RATE * numChannels * 2;
    uint16_t blockAlign = numChannels * 2;
    uint16_t bitsPerSample = 16;

    std::vector<uint8_t> buf(44 + dataBytes);
    auto writeStr = [&](size_t off, const char* s) { std::memcpy(buf.data() + off, s, 4); };
    auto writeU32 = [&](size_t off, uint32_t v) { std::memcpy(buf.data() + off, &v, 4); };
    auto writeU16 = [&](size_t off, uint16_t v) { std::memcpy(buf.data() + off, &v, 2); };

    writeStr(0, "RIFF");
    writeU32(4, chunkSize);
    writeStr(8, "WAVE");
    writeStr(12, "fmt ");
    writeU32(16, 16);
    writeU16(20, audioFormat);
    writeU16(22, numChannels);
    writeU32(24, sampleRate);
    writeU32(28, byteRate);
    writeU16(32, blockAlign);
    writeU16(34, bitsPerSample);
    writeStr(36, "data");
    writeU32(40, dataBytes);
    if (dataBytes > 0) {
        std::memcpy(buf.data() + 44, samples.data(), dataBytes);
    }
    return buf;
}

std::vector<uint8_t> makeSweep(double f0, double f1, double durationSec, double vol, bool square = false) {
    int count = static_cast<int>(SAMPLE_RATE * durationSec);
    std::vector<int16_t> s(count);
    double phase = 0.0;
    for (int i = 0; i < count; ++i) {
        double t = static_cast<double>(i) / count;
        double freq = f0 + (f1 - f0) * t;
        phase += 2.0 * PI * freq / SAMPLE_RATE;
        double wave = square ? (std::sin(phase) >= 0.0 ? 1.0 : -1.0) : std::sin(phase);
        double env = (1.0 - t) * (1.0 - t);
        if (i < 60) env *= (static_cast<double>(i) / 60.0);
        double val = wave * env * vol * 32767.0;
        s[i] = static_cast<int16_t>(std::clamp(val, -32767.0, 32767.0));
    }
    return buildWavFromSamples(s);
}

std::vector<uint8_t> makePageNoise(double durationSec, double vol) {
    int count = static_cast<int>(SAMPLE_RATE * durationSec);
    std::vector<int16_t> s(count);
    uint32_t rng = 0x12345678u;
    double lp = 0.0;
    for (int i = 0; i < count; ++i) {
        rng = rng * 1664525u + 1013904223u;
        double white = (static_cast<double>((rng >> 16) & 0xFFFF) / 32768.0) - 1.0;
        lp = lp * 0.72 + white * 0.28;
        double t = static_cast<double>(i) / count;
        double env = std::sin(PI * t) * (1.0 - 0.5 * t);
        double val = lp * env * vol * 32767.0;
        s[i] = static_cast<int16_t>(std::clamp(val, -32767.0, 32767.0));
    }
    return buildWavFromSamples(s);
}

std::vector<uint8_t> makeMelody(const std::vector<std::pair<double, double>>& notes, double vol) {
    std::vector<int16_t> all;
    for (const auto& [freq, dur] : notes) {
        int count = static_cast<int>(SAMPLE_RATE * dur);
        double phase = 0.0;
        for (int i = 0; i < count; ++i) {
            double t = static_cast<double>(i) / count;
            phase += 2.0 * PI * freq / SAMPLE_RATE;
            double wave = 0.7 * std::sin(phase) + 0.3 * std::sin(phase * 2.0);
            double env = std::min(1.0, i / 120.0) * (1.0 - 0.85 * t);
            double val = wave * env * vol * 32767.0;
            all.push_back(static_cast<int16_t>(std::clamp(val, -32767.0, 32767.0)));
        }
    }
    return buildWavFromSamples(all);
}

} // namespace

SoundEngine::SoundEngine() {
    // Minecraft-style crisp UI click
    clickWav_ = makeSweep(780.0, 420.0, 0.045, 0.28, true);
    // Satisfying wooden/item placement pops
    placeP1Wav_ = makeSweep(340.0, 620.0, 0.085, 0.34, false);
    placeP2Wav_ = makeSweep(440.0, 740.0, 0.085, 0.34, false);
    // Low thud for invalid slot
    invalidWav_ = makeSweep(190.0, 110.0, 0.11, 0.30, true);
    // Descending whoosh for undo
    undoWav_ = makeSweep(560.0, 260.0, 0.10, 0.28, false);
    // Soft paper rustle for book page turn
    pageTurnWav_ = makePageNoise(0.11, 0.30);
    // Bright C-major fanfare for victory
    winWav_ = makeMelody({{523.25, 0.11}, {659.25, 0.11}, {783.99, 0.11}, {1046.50, 0.32}}, 0.34);
    // Gentle two-tone chime for draw
    drawWav_ = makeMelody({{440.0, 0.14}, {392.0, 0.24}}, 0.28);
}

void SoundEngine::playBuffer(const std::vector<uint8_t>& wav) const {
    if (!enabled_ || wav.empty()) return;
    PlaySoundA(reinterpret_cast<LPCSTR>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

void SoundEngine::playClick() const { playBuffer(clickWav_); }
void SoundEngine::playPlaceP1() const { playBuffer(placeP1Wav_); }
void SoundEngine::playPlaceP2() const { playBuffer(placeP2Wav_); }
void SoundEngine::playInvalid() const { playBuffer(invalidWav_); }
void SoundEngine::playUndo() const { playBuffer(undoWav_); }
void SoundEngine::playPageTurn() const { playBuffer(pageTurnWav_); }
void SoundEngine::playWin() const { playBuffer(winWav_); }
void SoundEngine::playDraw() const { playBuffer(drawWav_); }

} // namespace audio
