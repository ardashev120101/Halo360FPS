/* words_screen: a page of words in the place of the picture, for when a program cannot go on: a crash, no level files. Every program has it:
   it is part of the file of its own words, one of which is linked into each. */
#ifndef WORDS_SCREEN_H
#define WORDS_SCREEN_H

/* The page, from now on: the head in large letters, the words, and small ones for whoever is asked for help (NULL: none). Drawn at once, whatever
   else runs. The background is the display's: blue << 24 | green << 16 | red << 8. The texts stay the caller's and have to last. */
void words_screen_say(unsigned int background, const char *head, const char *words, const char *small);

/* From then on called again and again: draws the page again when a picture took its place. Before words_screen_say it does nothing. One thread's. */
void words_screen_look(void);

#endif
