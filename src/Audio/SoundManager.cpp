#include "Audio/SoundManager.hpp"
#include <SFML/Audio/SoundChannel.hpp>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snake {

namespace {

constexpr unsigned int kSampleRate = 44100;
constexpr double kPi = 3.14159265358979323846;

std::vector<std::int16_t> synthToneSequence(
    const std::vector<std::pair<double, double>>& notesHzSec,
    double amplitude,
    bool softEnvelope = true) {
    std::vector<std::int16_t> samples;
    for (const auto& [freq, dur] : notesHzSec) {
        size_t count = static_cast<size_t>(dur * kSampleRate);
        for (size_t i = 0; i < count; ++i) {
            double t = static_cast<double>(i) / kSampleRate;
            double env = 1.0;
            if (softEnvelope) {
                double attack = std::min(1.0, t / 0.012);
                double release = std::min(1.0, (dur - t) / std::max(0.02, dur * 0.45));
                env = attack * release;
            }
            double wave = 0.0;
            if (freq > 1.0) {
                wave = 0.72 * std::sin(2.0 * kPi * freq * t) +
                       0.28 * std::sin(4.0 * kPi * freq * t);
            }
            double s = wave * amplitude * env * 32767.0;
            samples.push_back(static_cast<std::int16_t>(s));
        }
    }
    return samples;
}

std::vector<std::int16_t> synthAmbientLoop() {
    // 8-bar calm pentatonic synth arpeggio (~4.8 seconds seamless loop)
    const double notes[] = {
        261.63, 329.63, 392.00, 493.88, 392.00, 329.63,
        293.66, 349.23, 440.00, 523.25, 440.00, 349.23,
        220.00, 261.63, 329.63, 392.00, 329.63, 261.63,
        196.00, 246.94, 293.66, 392.00, 293.66, 246.94,
    };
    std::vector<std::int16_t> samples;
    const double noteDur = 0.22;
    for (double f : notes) {
        size_t count = static_cast<size_t>(noteDur * kSampleRate);
        for (size_t i = 0; i < count; ++i) {
            double t = static_cast<double>(i) / kSampleRate;
            double env = std::min(1.0, t / 0.025) * std::min(1.0, (noteDur - t) / 0.08);
            double pad = std::sin(2.0 * kPi * (f * 0.5) * t) * 0.35;
            double bell = std::sin(2.0 * kPi * f * t) * 0.55;
            double s = (pad + bell) * 0.22 * env * 32767.0;
            samples.push_back(static_cast<std::int16_t>(s));
        }
    }
    return samples;
}

std::vector<std::int16_t> synthCrash() {
    const double dur = 0.28;
    size_t count = static_cast<size_t>(dur * kSampleRate);
    std::vector<std::int16_t> samples(count);
    uint32_t rng = 0x12345678u;
    for (size_t i = 0; i < count; ++i) {
        double t = static_cast<double>(i) / kSampleRate;
        double env = std::exp(-t * 10.0);
        double freq = 140.0 - 95.0 * (t / dur);
        double tone = std::sin(2.0 * kPi * freq * t);
        rng = rng * 1664525u + 1013904223u;
        double noise = (static_cast<double>(rng & 0xFFFF) / 32768.0 - 1.0) * 0.45;
        samples[i] = static_cast<std::int16_t>((tone * 0.65 + noise) * 0.55 * env * 32767.0);
    }
    return samples;
}

} // namespace

bool SoundManager::init() {
    if (initialized_) return true;
    const std::vector<sf::SoundChannel> mono{sf::SoundChannel::Mono};

    auto bgm = synthAmbientLoop();
    auto move = synthToneSequence({{520.0, 0.032}}, 0.18);
    auto eat = synthToneSequence({{587.33, 0.055}, {880.0, 0.095}}, 0.42);
    auto crash = synthCrash();
    auto click = synthToneSequence({{720.0, 0.025}}, 0.22);

    bool ok = true;
    ok &= bgmBuffer_.loadFromSamples(bgm.data(), bgm.size(), 1, kSampleRate, mono);
    ok &= moveBuffer_.loadFromSamples(move.data(), move.size(), 1, kSampleRate, mono);
    ok &= eatBuffer_.loadFromSamples(eat.data(), eat.size(), 1, kSampleRate, mono);
    ok &= crashBuffer_.loadFromSamples(crash.data(), crash.size(), 1, kSampleRate, mono);
    ok &= clickBuffer_.loadFromSamples(click.data(), click.size(), 1, kSampleRate, mono);

    if (!ok) return false;

    bgmSound_ = std::make_unique<sf::Sound>(bgmBuffer_);
    bgmSound_->setLooping(true);
    moveSound_ = std::make_unique<sf::Sound>(moveBuffer_);
    eatSound_ = std::make_unique<sf::Sound>(eatBuffer_);
    crashSound_ = std::make_unique<sf::Sound>(crashBuffer_);
    clickSound_ = std::make_unique<sf::Sound>(clickBuffer_);

    initialized_ = true;
    applyVolumes(musicVol_, moveVol_, eatVol_, crashVol_);
    return true;
}

void SoundManager::applyVolumes(int musicVol, int moveVol, int eatVol, int crashVol) {
    musicVol_ = musicVol;
    moveVol_ = moveVol;
    eatVol_ = eatVol;
    crashVol_ = crashVol;
    if (!initialized_) return;
    bgmSound_->setVolume(static_cast<float>(musicVol_));
    moveSound_->setVolume(static_cast<float>(moveVol_));
    eatSound_->setVolume(static_cast<float>(eatVol_));
    crashSound_->setVolume(static_cast<float>(crashVol_));
    clickSound_->setVolume(static_cast<float>(moveVol_));
}

void SoundManager::startMusic() {
    if (!initialized_) return;
    if (bgmSound_->getStatus() != sf::SoundSource::Status::Playing) {
        bgmSound_->play();
    }
}

void SoundManager::stopMusic() {
    if (!initialized_) return;
    bgmSound_->stop();
}

void SoundManager::playMove() {
    if (initialized_ && moveVol_ > 0) moveSound_->play();
}

void SoundManager::playEat() {
    if (initialized_ && eatVol_ > 0) eatSound_->play();
}

void SoundManager::playCrash() {
    if (initialized_ && crashVol_ > 0) crashSound_->play();
}

void SoundManager::playClick() {
    if (initialized_ && moveVol_ > 0) clickSound_->play();
}

} // namespace snake
