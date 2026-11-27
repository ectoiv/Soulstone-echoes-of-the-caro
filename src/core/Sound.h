#pragma once

#include <cstdint>
#include <vector>

namespace audio {

// Lightweight procedural sound synthesizer using Win32 in-memory PCM WAV playback.
// Requires zero external audio files.
class SoundEngine {
public:
    SoundEngine();

    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool isEnabled() const { return enabled_; }

    void playClick() const;
    void playPlaceP1() const;
    void playPlaceP2() const;
    void playInvalid() const;
    void playUndo() const;
    void playPageTurn() const;
    void playWin() const;
    void playDraw() const;

private:
    void playBuffer(const std::vector<uint8_t>& wav) const;

    bool enabled_ = true;
    std::vector<uint8_t> clickWav_;
    std::vector<uint8_t> placeP1Wav_;
    std::vector<uint8_t> placeP2Wav_;
    std::vector<uint8_t> invalidWav_;
    std::vector<uint8_t> undoWav_;
    std::vector<uint8_t> pageTurnWav_;
    std::vector<uint8_t> winWav_;
    std::vector<uint8_t> drawWav_;
};

} // namespace audio
