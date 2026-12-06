#include "audio.h"

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <QUrl>

#include <array>
#include <memory>

namespace {
constexpr std::array filenames{
    "ui_click.wav", "piece_move.wav", "piece_capture.wav", "piece_promotion.wav",
    "king_check.wav", "game_over.wav", "game_victory.wav", "piece_select.wav"
};

QUrl audioUrl(const char* name)
{
    return QUrl(QStringLiteral("qrc:/assets/sfx/") + QString::fromLatin1(name));
}

class Audio {
public:
    Audio()
    {
        for (size_t i = 0; i < effects.size(); ++i)
            for (auto& voice : effects[i])
                voice.setSource(audioUrl(filenames[i]));
        music.setAudioOutput(&output);
        music.setLoops(QMediaPlayer::Infinite);
    }

    void update()
    {
        if (!enabled || (!menu && !game)) {
            music.stop();
            return;
        }
        const auto source = audioUrl(game ? "game_bgm.mp3" : "menu_bgm.mp3");
        output.setVolume(game ? gameVolume : menuVolume);
        if (music.source() != source)
            music.setSource(source);
        if (music.playbackState() != QMediaPlayer::PlayingState && output.volume() > 0)
            music.play();
    }

    std::array<std::array<QSoundEffect, 2>, AUDIO_SFX_COUNT> effects;
    QAudioOutput output;
    QMediaPlayer music;
    float menuVolume = 0.55f;
    float gameVolume = 0.55f;
    bool enabled = true;
    bool menu = false;
    bool game = false;
};

std::unique_ptr<Audio> audio;
}

bool audio_init()
{
    audio = std::make_unique<Audio>();
    return true;
}

void audio_shutdown() { audio.reset(); }

void audio_set_enabled(bool enabled)
{
    if (!audio || enabled == audio->enabled)
        return;
    audio->enabled = enabled;
    if (!enabled)
        for (auto& effect : audio->effects)
            for (auto& voice : effect)
                voice.stop();
    audio->update();
}

void audio_set_sfx_volume(float volume)
{
    if (audio)
        for (auto& effect : audio->effects)
            for (auto& voice : effect)
                voice.setVolume(volume);
}

void audio_set_menu_music_volume(float volume)
{
    if (audio && audio->menuVolume != volume) {
        audio->menuVolume = volume;
        audio->update();
    }
}

void audio_set_game_music_volume(float volume)
{
    if (audio && audio->gameVolume != volume) {
        audio->gameVolume = volume;
        audio->update();
    }
}

void audio_set_menu_music_active(bool active)
{
    if (audio && audio->menu != active) {
        audio->menu = active;
        audio->update();
    }
}

void audio_set_game_music_active(bool active)
{
    if (audio && audio->game != active) {
        audio->game = active;
        audio->update();
    }
}

bool audio_is_loaded(AudioSfx effect)
{
    return audio && effect >= 0 && effect < AUDIO_SFX_COUNT && audio->effects[effect].front().isLoaded();
}

void audio_play(AudioSfx effect)
{
    if (!audio || !audio->enabled || !audio_is_loaded(effect))
        return;
    for (auto& voice : audio->effects[effect]) {
        if (voice.isLoaded() && !voice.isPlaying()) {
            voice.play();
            return;
        }
    }
}
