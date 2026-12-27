/*
PLAY_WORDS.H

Halo 360 FPS (2026-12-22): play_words.c, the words a level's scripts put on the screen, told in the log.
*/
#ifndef __PLAY_WORDS_H
#define __PLAY_WORDS_H

/* kind: "objective", "hint" or "title"; index: which of the level's own list */
void play_words(char const *kind, long index);

#endif
