/*
LOCAL_GAME_SKILL.C

Halo 360 FPS: BOT SKILL on the page SELECT BOTS
(bots_page.c): the six levels' names and help texts, and the level last
played. That one is kept as the game keeps the last map and gametype
(saved_game_files.c's z:\lastmpmp.txt and z:\lastmpvr.txt): a small file of
its own, z:\lastbots.txt, with the level's name.
*/

#include "cseries.h"
#include "errors.h"
#include "tag_files/files.h"

#include "bots.h"
#include "local_game_skill.h"

#include <string.h>

#define KEPT_FILE "z:\\lastbots.txt"
/* the file's size: the name, the rest zeros */
#define KEPT_FILE_SIZE 16

char const *const local_game_skill_names[NUMBER_OF_BOTS_SKILLS] =
{
	"RECRUIT", "EASY", "NORMAL", "HEROIC", "VETERAN", "LEGENDARY",
};

/* (three lines at most, the box shows no fourth; what they say is what
bots.c's table and bots_combat.c's rules do) */
char const *const local_game_skill_help[NUMBER_OF_BOTS_SKILLS] =
{
	"For new players. They see you late, miss\r\n"
	"often and throw no grenades.",
	"They react slowly, aim loosely and\r\n"
	"seldom throw a grenade.",
	"A casual game. They pace their shots, aim\r\n"
	"for the head and back off when losing.",
	"An even match for a good player. They shoot\r\n"
	"sooner, and charge you when you are weak.",
	"Hard, even for a good player. They take high\r\n"
	"ground and throw grenades where you hid.",
	"The hardest. They see you from far away,\r\n"
	"react almost at once and seldom miss.",
};

short local_game_skill_kept(void)
{
	struct file_reference file;
	char name[KEPT_FILE_SIZE + 1];
	short skill;

	memset(name, 0, sizeof(name));
	if (file_reference_create_from_path(&file, KEPT_FILE, FALSE) && file_exists(&file) &&
		file_open(&file, FLAG(_permission_read_bit)))
	{
		if (!file_read(&file, KEPT_FILE_SIZE, name))
			name[0] = 0;
		file_close(&file);
	}
	for (skill = 0; skill < NUMBER_OF_BOTS_SKILLS; skill++)
	{
		if (!strcmp(name, local_game_skill_names[skill]))
			return skill;
	}
	return bots_skill();
}

void local_game_skill_keep(short skill)
{
	struct file_reference file;
	char name[KEPT_FILE_SIZE];

	memset(name, 0, sizeof(name));
	strncpy(name, local_game_skill_names[skill], sizeof(name) - 1);
	if (file_reference_create_from_path(&file, KEPT_FILE, FALSE) && file_create(&file) &&
		file_open(&file, FLAG(_permission_write_bit)))
	{
		if (!file_write(&file, KEPT_FILE_SIZE, name))
			error(_error_silent, "failed to write to '%s'", KEPT_FILE);
		file_close(&file);
	}
	else
	{
		error(_error_silent, "failed to open '%s'", KEPT_FILE);
	}
}
