#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AudioSfx {
    AUDIO_SFX_UI_CLICK = 0,
    AUDIO_SFX_MOVE = 1,
    AUDIO_SFX_CAPTURE = 2,
    AUDIO_SFX_PROMOTION = 3,
    AUDIO_SFX_CHECK = 4,
    AUDIO_SFX_GAME_OVER = 5,
    AUDIO_SFX_VICTORY = 6,
    AUDIO_SFX_PIECE_SELECT = 7,
    AUDIO_SFX_COUNT = 8
} AudioSfx;

bool audio_init(void);
void audio_shutdown(void);

void audio_set_enabled(bool enabled);

void audio_set_sfx_volume(float volume);
void audio_set_menu_music_volume(float volume);
void audio_set_game_music_volume(float volume);

bool audio_is_loaded(AudioSfx sfx);
void audio_play(AudioSfx sfx);

void audio_set_menu_music_active(bool active);
void audio_set_game_music_active(bool active);

#ifdef __cplusplus
}
#endif

#endif
