/*
TERMINAL.H

header included in hcex build.
*/

#ifndef __TERMINAL_H
#define __TERMINAL_H
#pragma once

/* ---------- headers */

#include "dialogs/edit_text.h"
#include "input/input.h"
#include "math/real_math.h"

/* ---------- constants */

enum
{
	TERMINAL_PRINTF_MAXIMUM_LINE_LENGTH = 255,
	TERMINAL_GETS_MAXIMUM_KEYS = 32,
	TERMINAL_GETS_MAXIMUM_LINE_LENGTH = 255,
	TERMINAL_GETS_MAXIMUM_PROMPT_LENGTH = 31,
	TERMINAL_TAB_STOP_COUNT = 3,
};

/* ---------- macros */

/* ---------- structures */

struct terminal_gets_state
{
	short key_count;
	struct key_stroke keys[TERMINAL_GETS_MAXIMUM_KEYS];
	real_argb_color color;
	char prompt[TERMINAL_GETS_MAXIMUM_PROMPT_LENGTH+1];
	char result[TERMINAL_PRINTF_MAXIMUM_LINE_LENGTH+1];
	struct edit_text edit;
};

/* ---------- prototypes/TERMINAL.C */

void terminal_initialize(
	void);
void terminal_dispose(
	void);
void terminal_clear(void);
boolean terminal_gets_active(void);
boolean terminal_gets_begin(struct terminal_gets_state *state);
void terminal_gets_end(struct terminal_gets_state *state);
void terminal_draw(
	void);
boolean terminal_update(void);
/* port (Halo 360 FPS, piece 5): the drawing's side's copy of what terminal_draw draws */
void terminal_hand_over(void);
void terminal_printf(real_argb_color const *color, char const *format, ...);
/* port: kinds of what is logged, and whether the console shows a kind on
screen (config.toml's game.console_log) */
enum
{
	_terminal_message_serious = 0,
	_terminal_message_important,
	_terminal_message_chatter,
};
boolean terminal_shows(short kind);
/* port: whether a command someone typed is running (hs_compile_and_evaluate):
what it logs, its errors too, is its answer, always shown */
extern boolean terminal_command_running;
/* port (Halo 360 FPS, 2026-12-04): TRUE while the commands a test or start-up file gives run
(HALO_TICK_COMMANDS in game.c; init.txt on the Xbox 360, console.c): what terminal_printf would
put on the screen goes to the log instead (platform_log), so that their answers and what they
log ("true", "structure culling: ...", "WARNING: object_create ...") are kept but not shown.
Asserts, halts and errors that are not silent still reach the screen (errors.c) */
extern boolean terminal_printf_to_log;

/* ---------- globals */

extern boolean terminal_render_enable;

/* ---------- public code */

#endif // __TERMINAL_H
