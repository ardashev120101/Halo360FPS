/* xbox360/door.h (2026-12-25): all that our side of a program inside the Xbox's own system asks of that system.

   Ours (the game, our drawing, the C library they are used to) is compiled by the usual 32-bit rules for calls, the system's side (xbox360/ *.c) by xsdk's own compiler, by Microsoft's. doors.py makes a
   converter for every name of this page, and it holds for whole numbers and pointers of 32 bits, eight at the most, and one such for an answer. So no door has a fraction, a 64-bit number, a structure by value or an
   open list of arguments; doors.py refuses the page otherwise. A number of 64 bits goes through memory, where both sides see it alike.

   No door stands still. The threads that carry the game do their own turns (xbox360/system/xenon_threads.c), and if one of them waited inside the system, everybody else on its hardware thread would wait with it. What
   can take time is given to the clerk, a thread of the system's own: door_give, and then its `done` is looked at between the others' turns. */
#ifndef CONSOLE_XSDK_DOOR_H
#define CONSOLE_XSDK_DOOR_H
#include <stdint.h>

#ifdef BEHIND_THE_DOOR          /* xbox360/ *.c: the function that the converter leads to */
#define DOOR(name) behind_##name
#else
#define DOOR(name) door_##name
#endif

/* ---------- words */

void DOOR(say)(const char *line, uint32_t bytes);     /* in our own builds to the Mac (mac.txt beside the program); put by, and written by another thread. Without the end of the line */
void DOOR(lines_to_drive)(uint32_t on);               /* and into the log beside the program from here on; a crash does so by itself */
void DOOR(not_there)(const char *name);               /* a name that no back's file offers yet was called: said once each (doors.py makes the calls) */

/* the fractions at odd addresses that fault.c has read and written by hand so far, and where: to the log */
void DOOR(by_hand_so_far)(void);

/* ---------- the end */

void DOOR(leave)(uint32_t code);                      /* what waits is written, and the console goes back to who started us (Aurora, or the dashboard). Does not come back */
/* after a crash of the program that everybody has: this function of ours, with the few lines that a report needs, on the thread that crashed. When it comes back the program ends (fault.c). A try has the console begin anew instead */
struct door_crash
{
	const char *report;
	uint32_t first;               /* 1: it is the thread that asked for the page that has crashed */
};
void DOOR(crash_page)(void (*page)(void *crash));     /* a struct door_crash */
void DOOR(rest)(uint32_t milliseconds);               /* for such a page alone, when the game is over: the one door that waits */

/* ---------- where we are */

/* the drive that this program was started from, as its files' names begin here: "usb:", "usb1:", "hdd:"; "": from somewhere else. (The system numbers its USB drives anew at every start, in no order that holds: with two of them "usb:" is now the one, now
   the other. Seen 2026-12-26, 13:49, on console three) */
void DOOR(own_drive)(char name[8]);

/* ---------- the clock */

struct door_time { uint64_t seconds; uint32_t microseconds; int32_t zone_minutes; };   /* since 1970, as in Greenwich; and how much later the clock on the wall is */
void DOOR(time)(struct door_time *time);

/* ---------- memory */

/* the piece of `bytes` at just this address as the graphics chip counts, seen at xbox360/places.h's XENON_WINDOW + it; pages of 16 MB, so both are whole ones. NULL: it is not to be had there */
void *DOOR(memory)(uint32_t chip_address, uint32_t bytes);
struct door_memory { uint32_t all_kb, free_kb, piece_mb, piece_at; };   /* what a program may have, what is left of it, the largest unbroken piece with such pages and its address as the chip counts */
void DOOR(memory_left)(struct door_memory *left, uint32_t look_for_pieces);

/* ---------- the processor */

/* a thread of the system's on hardware thread 0 to 5 and no other, that runs entry(argument), ours, on a stack of so many bytes: 0, or the system's refusal */
uint32_t DOOR(thread)(uint32_t hardware, void (*entry)(void *argument), void *argument, uint32_t stack_bytes);
/* this hardware thread has nothing to do for so long: the system's own threads that wait for it have a turn */
void DOOR(turn)(void);

/* ---------- controllers: what each of the four says now, as the Xbox's own driver has it. The same report that our USB driver gets (xenon-controllers), field for field */

struct door_pad { uint32_t there, number; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };   /* number: another one with every report that differs. buttons: the report's own bits */
void DOOR(pads)(struct door_pad pads[4]);
void DOOR(rumble)(uint32_t place, uint32_t left, uint32_t right);   /* 0 to 255 */
/* for a page of words alone: the next press that nobody has asked for yet, of a controller's button or of the Xbox's media remote, which is no controller to door_pads: its number as XInput has it, 0: none */
enum { DOOR_KEY_A = 0x5800, DOOR_KEY_B = 0x5801, DOOR_KEY_START = 0x5814 };
uint32_t DOOR(key)(void);

/* ---------- the system's own pictures over ours (guide.c): the Guide that the Xbox button opens, its questions, a controller that has gone */

/* is one of them there? The system keeps the controllers from the game meanwhile */
uint32_t DOOR(guide)(void);
/* At the end of each of our pictures, on the thread that hands it over. `room`: 64 words side by side in the ring of orders, which the system fills: with a mark, or, when it has something to show, with a call of orders
of its own as well, which draw our picture and theirs over it into a picture of the system's. Then `drawn` is 1, the chip's state and its fast memory are as those orders leave them, and `shown` is that picture's address as
the chip counts, to be shown in the place of ours */
struct door_over { volatile uint32_t *room; const void *picture; uint32_t drawn, shown; };
void DOOR(over)(struct door_over *over);
/* the display's next picture is as large as ours, 1280 by 720, or, 1, as the system's last one: told between the lock of the display's registers and the new address */
void DOOR(size)(uint32_t system);
void DOOR(page)(uint32_t open);     /* a test's: a question of the system's own on the screen, without a hand at a button; 0: away with it */
uint32_t DOOR(wide)(void);          /* the television is a wide one (16:9), as the Xbox is set; 0: a 4:3 one */

/* ---------- the network: the Xbox's own sockets, once the clerk has done DOOR_NET. None of them ever waits: what would have to wait answers -10035. Less than 0 is Winsock's number for why it did not go, turned round.
Addresses and ports are as on the wire, which is this processor's own order. Our lwIP stands on these (xbox360/network/wire.c), and the game's network on that */

struct door_network { uint32_t address; uint8_t card[6], cable, unused; };   /* the console's address at home, 0 while it has none; its card's; is there a line in it */
void DOOR(net_here)(struct door_network *here);
int32_t DOOR(net_open)(uint32_t stream);                                     /* 1 a connection, 0 packets -> its number */
int32_t DOOR(net_close)(int32_t line);
int32_t DOOR(net_bind)(int32_t line, uint32_t port, uint32_t again);         /* on every address of ours. port 0: any. again: although the last game's connections still hold it -> the port */
int32_t DOOR(net_connect)(int32_t line, uint32_t address, uint32_t port);    /* begun; how it goes on says net_which -> the port it has here */
int32_t DOOR(net_listen)(int32_t line, uint32_t callers);
int32_t DOOR(net_accept)(int32_t line, uint32_t *address, uint32_t *port);   /* -> the caller's number */
int32_t DOOR(net_send)(int32_t line, const void *bytes, uint32_t length, uint32_t address, uint32_t port);   /* port 0: a connection -> how many went */
int32_t DOOR(net_take)(int32_t line, void *bytes, uint32_t room, uint32_t *address, uint32_t *port);         /* -> how many came; of a connection, 0: the other side sends no more */
int32_t DOOR(net_last)(int32_t line);                                        /* nothing more will be sent */
enum { DOOR_LINES = 64, DOOR_COMES = 1, DOOR_GOES = 2, DOOR_FAILED = 4 };    /* something to take, or a caller; room to send, or connected; not connected */
struct door_lines { uint32_t count; int32_t line[DOOR_LINES]; uint8_t ask[DOOR_LINES], is[DOOR_LINES]; };
int32_t DOOR(net_which)(struct door_lines *lines);                           /* `is`, of what each was asked -> how many have something */
int32_t DOOR(net_name)(const char *host, uint32_t *address);                 /* 1: *address has it; 0: not yet, ask again; -1: there is none, or nobody to ask */

/* ---------- what can take time: the clerk */

enum door_kind
{
	DOOR_OPEN,                 /* path, flags (below), -> the file's number */
	DOOR_CLOSE,                /* file */
	DOOR_READ,                 /* file, to, bytes; `at` where, or -1: where the last one ended -> bytes */
	DOOR_WRITE,                /* the same */
	DOOR_SEEK,                 /* file, from (0 the beginning, 1 here, 2 the end); `at` -> `at` */
	DOOR_LENGTH,               /* file; `at` its new length */
	DOOR_SYNC,                 /* file: all of it is on the drive */
	DOOR_LOOK,                 /* path, or NULL and the file, struct door_look */
	DOOR_FOLDER,               /* path -> the folder's number */
	DOOR_FOLDER_NEXT,          /* folder, struct door_name -> 1, or 0: that was the last */
	DOOR_FOLDER_CLOSE,         /* folder */
	DOOR_FOLDER_MAKE,          /* path */
	DOOR_NAME,                 /* path, its new path */
	DOOR_AWAY,                 /* path: a file or an empty folder */
	DOOR_ROOM,                 /* path, struct door_room */
	DOOR_CHIP,                 /* struct door_chip: the graphics chip is ours from now on (below) */
	DOOR_CHIP_BACK,            /* and the system's again: before the end */
	DOOR_SOUND,                /* struct door_sound: played from now on (below) */
	DOOR_NET,                  /* the network begins (above) */
	DOOR_KINDS
};
enum { DOOR_TO_READ = 1, DOOR_TO_WRITE = 2, DOOR_MAKES = 4, DOOR_EMPTIES = 8, DOOR_AT_THE_END = 16, DOOR_ONLY_NEW = 32, DOOR_STRAIGHT = 64 /* a test's: clerk.c, moved */ };
struct door_look { uint64_t bytes, changed; uint32_t folder; };      /* changed: seconds since 1970 */
struct door_name { char name[256]; struct door_look is; };
struct door_room { uint64_t bytes, free_bytes; };

/* The graphics chip. The system keeps it set up and gives it to a program that brings the ring of its orders and a picture to show; from then on ours speaks to it by its registers, as it does without that system
   (xbox360/graphics/chip_xsdk.inl). All addresses are the chip's */
struct door_chip
{
	uint32_t ring, ring_log2;        /* the ring of orders, and the power of two of its length in 8 bytes */
	uint32_t read_at, read_block;    /* where the chip writes how far it has read, and the power of two of how often, in 8 bytes */
	uint32_t screen;                 /* a picture of 1280 by 720, 32 bits, in the chip's own tiles: shown at once, stretched to the television by the display */
	uint32_t width, height;          /* the answer: the size shown. Another one than 1280 by 720: an old television's, which ours cannot draw for yet */
	uint32_t output_width, output_height;
	uint32_t narrow;                 /* the colours go out as 16 to 235, as video has them, in the place of 0 to 255 (chip.c, the table) */
};

/* Sound: 48,000 pairs of 16-bit numbers a second, left and right, from a ring in our memory. A thread of the system's own takes them out in pieces of 256 pairs and hands them to the kernel a few pieces ahead */
enum { DOOR_SOUND_PAIRS = 16384 };       /* a third of a second */
struct door_sound
{
	int16_t ring[DOOR_SOUND_PAIRS][2];
	volatile uint32_t written;       /* ours: pairs put in since the start */
	volatile uint32_t taken;         /* theirs: pairs taken out */
	volatile uint32_t ahead;         /* theirs: pairs that the kernel has and has not played yet */
	volatile uint32_t silent;        /* theirs: pieces that were asked for and not there */
};

/* one piece of work: whoever asks fills it in, gives it, and may not touch it until `done` is 1. A path begins at Halo's folder, or names its drive */
struct door_work
{
	volatile uint32_t done;
	uint32_t kind;
	uint32_t file;
	const char *path;
	void *with;                /* the bytes, the answer's structure, or the second path */
	uint32_t bytes, how;
	uint64_t at;
	int32_t result;            /* less than 0: it did not go, and `error` is why, by the C library's numbers */
	int32_t error;
	struct door_work *next;    /* the clerk's */
};
void DOOR(give)(struct door_work *work);

#endif
