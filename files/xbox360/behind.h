/* behind.h: what the files behind the doors (xbox360/) have of each other */
#ifndef CONSOLE_XSDK_BEHIND_H
#define CONSOLE_XSDK_BEHIND_H
#define BEHIND_THE_DOOR
#include "door.h"
#include "xsdk/kernel.h"
#include "xsdk/thread.h"

void say_begins(void);
void say_ends(void);      /* what still waits is written */
void clerk_begins(void);
void clerk_ends(void);
void faults_are_ours(void);   /* fault.c */
__attribute__((format(printf, 1, 2))) void line(const char *format, ...);   /* fault.c: a line put by, as behind_say puts it. Not the kit's printf, which writes to the drive before it comes back */
int32_t chip_taken(struct door_chip *chip);   /* chip.c */
void chip_given_back(void);
void chip_colours(void);      /* the table through which every colour goes, as ours needs it */
/* television.c: how a picture lies on the television, of ours (1280 by 720) or of the system's */
enum { TELEVISION_NUMBERS = 16 };
struct television { uint32_t width, height, pitch, numbers[TELEVISION_NUMBERS]; };
bool television_shows(uint32_t picture);                   /* our first one, at this address of the chip's: every size that the Xbox sends will do. false: the display did not take it */
void television_sends(uint32_t *width, uint32_t *height);  /* what the Xbox sends, by its kernel's word */
void television_plan(uint32_t width, uint32_t height, uint32_t pitch, struct television *as);
void television_takes(const struct television *as);
void television_let_go(void);                              /* before a crashed program ends */
void television_ends(void);                                /* before the program ends by itself */
void guide_begins(volatile uint32_t *system_mark);   /* guide.c */
bool guide_is_open(void);     /* guide.c: a page of the system's, dead or not */
bool guide_is_dead(void);
uint32_t pads_raw_buttons(void);   /* pads.c */
void ours_give_way(bool yes); /* ground.c */
int32_t sound_begins(struct door_sound *from);   /* sound.c */
void sound_ends(void);
int32_t net_begins(void);   /* net.c */

/* a thread of the system's own beside the game: on that hardware thread, `above` steps over ours in rank */
bool aide(uint32_t (*work)(void *), void *with, uint32_t hardware, int32_t above, uint32_t stack_bytes);

#endif
