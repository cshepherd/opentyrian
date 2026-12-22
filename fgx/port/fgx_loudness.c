/* FGX: src/loudness.c and src/lds_play.c, which play Tyrian's music on an
 * emulated AdLib through SDL's audio.  There is no sound yet: when there is, the
 * music and the samples will be the IIgs's Ensoniq's, and this is where they
 * go.  Until then the game runs as it does with --no-sound. */
#include "loudness.h"

#include "lds_play.h"

int audioSampleRate = 0;
unsigned int song_playing = 0;
bool audio_disabled = true, music_disabled = false, samples_disabled = false;

bool playing = false, songlooped = false;   /* lds_play.c's */

bool init_audio(void) { audio_disabled = true; return false; }
void deinit_audio(void) { }

void play_song(unsigned int song_num) { (void)song_num; }
void restart_song(void) { }
void stop_song(void) { }
void fade_song(void) { }

void set_volume(Uint8 musicVolume, Uint8 sampleVolume) { (void)musicVolume; (void)sampleVolume; }

void multiSamplePlay(const Sint16 *samples, size_t sampleCount, Uint8 chan, Uint8 vol)
{
	(void)samples; (void)sampleCount; (void)chan; (void)vol;
}
