#pragma once

#include <SFML/Audio/Sound.hpp>
#include <SFML/Audio/SoundBuffer.hpp>
#include <memory>

namespace snake {

class SoundManager {
public:
    bool init();

    void applyVolumes(int musicVol, int moveVol, int eatVol, int crashVol);

    void startMusic();
    void stopMusic();

    void playMove();
    void playEat();
    void playCrash();
    void playClick();

private:
    sf::SoundBuffer bgmBuffer_;
    sf::SoundBuffer moveBuffer_;
    sf::SoundBuffer eatBuffer_;
    sf::SoundBuffer crashBuffer_;
    sf::SoundBuffer clickBuffer_;

    std::unique_ptr<sf::Sound> bgmSound_;
    std::unique_ptr<sf::Sound> moveSound_;
    std::unique_ptr<sf::Sound> eatSound_;
    std::unique_ptr<sf::Sound> crashSound_;
    std::unique_ptr<sf::Sound> clickSound_;

    bool initialized_ = false;
    int musicVol_ = 50;
    int moveVol_ = 50;
    int eatVol_ = 50;
    int crashVol_ = 50;
};

} // namespace snake
