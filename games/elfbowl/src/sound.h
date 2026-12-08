/* elfbowl's sounds. The roll, the gutter, the crash, the clatter and the menu clack are games-for-dad bowling's (made
 * for its original game, and the clack from frozenjs/minigolf: CREDITS); everything else, the elves' voices, the
 * jingles, the crowd, the bumper's boing and the music, is synthesized by tools/make-audio.mjs. The roll is pitched by
 * the throw's speed and cut when the ball arrives or drops into the channel. */
#ifndef ELFBOWL_SOUND_H
#define ELFBOWL_SOUND_H

typedef enum {
  SND_CLACK, SND_GUTTER, SND_PINCLACK, SND_PINHIT, SND_ROLL,
  SND_SPARE, SND_STRIKE, SND_WHEE, SND_EEK, SND_GIGGLE, SND_YAY, SND_AWW, SND_BOING, SND_HOP, SND_STAR, SND_TURN, SND_JINGLE,
  SND_MUSIC, SND_COUNT
} bw_snd;

void bw_sound_init(void);
void bw_sound_play(bw_snd s, float volume, float pitch);
void bw_sound_stop(bw_snd s); /* the roll, the music */
/* the music: starts it looping (once), at this volume */
void bw_music(float volume);
/* sounds started so far, by kind (debug fields: the audio check reads them) */
extern int bw_sound_count[SND_COUNT];

#endif
