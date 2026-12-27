/* local_game_skill.h: the bots' skill levels as the page SELECT BOTS
(bots_page.c) shows them, and the one last played, kept on the drive (Halo 360 FPS;
game/source/bots/local_game_skill.c) */
#ifndef HALO_LOCAL_GAME_SKILL_H
#define HALO_LOCAL_GAME_SKILL_H

#include "bots_combat.h"

/* by level (bots_combat.h's _bots_skill_recruit up): the name, and the
screen's help text while the row is chosen */
extern char const *const local_game_skill_names[NUMBER_OF_BOTS_SKILLS];
extern char const *const local_game_skill_help[NUMBER_OF_BOTS_SKILLS];

/* the level of the last game started from the screen, from the drive; none
kept: the setting's (bots.skill, normal unless set) */
short local_game_skill_kept(void);
/* kept for the next start of the program */
void local_game_skill_keep(short skill);

#endif
