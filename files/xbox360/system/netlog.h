/* netlog: what the console prints, and any crash, sent to the Mac.
   Shared by our XeLL build and by netstub. */
#ifndef NETLOG_H
#define NETLOG_H

/* Call once, after network_init(). From then on every line printed with
   printf also goes out as a UDP broadcast on port 7360, as
   "x360log <name>: <line>". Also arms the crash report: on a crash the report
   is sent, shown on the screen when the display reads sanely, and broadcast
   every two seconds until the Mac sends the next build. The console is not
   restarted (since 2026-12-05: a restart ends the hack). */
void netlog_start(const char *name);

/* What a crashed build runs while it shows its report, in place of the plain
   network poll: netload registers netload_poll here, so the Mac can send the
   next build to a crashed console and carry on with no restart (a restart
   can lose the hack). If nothing arrives the console waits in the report. */
void netlog_on_crash_poll(void (*poll)(void));

/* Text printed on other hardware threads than the first is kept and sent by
   the first: call this often from the first thread (netload_poll does). */
void netlog_flush(void);

/* on = 1: the first thread has a frame to make, a game's: what it prints is
   kept too, and each netlog_flush sends for a slice of time at most (150 us).
   0, as at the start: everything there is, at once; before the program ends. */
void netlog_share(int on);
/* since the last call: lines sent, us it took in all, the longest netlog_flush
   in us, the most characters that waited */
void netlog_numbers(unsigned int numbers[4]);

/* For a program that keeps its log on the drive:
   take gets all printed text, on any thread, and returns 1 while it keeps it;
   then only a few kinds of lines go over the network (is_wanted).
   When it returns 0 everything goes over the network again. NULL: no more. */
void netlog_to_disk(int (*take)(const char *text, unsigned int length));
/* whether a crash is being reported */
int netlog_crashed(void);
/* 0 once the first hardware thread has crashed (it alone uses the network then), -1 before; a crash on
   another thread leaves the network to the first, which sends its report (parked_report) */
int netlog_crash_thread(void);

/* on = 0: printed text stops going to the screen (it still goes to the Mac).
   For programs that draw with the GPU; use this, not console_close(), which
   would also stop the copies to the Mac. */
void netlog_screen(int on);

/* The start-up text kept off the screen (2026-12-06: the game started from the launcher shows no
   libxenon text). Call netlog_screen_hold right after xenos_init, in place of console_init: the
   screen is cleared to black and what is printed is kept in memory (it still goes to the Mac once
   netlog_start has run). netlog_screen_release(1) then draws what was kept and lets the text go on
   to the screen (netlog_screen(0) still stops it later); netlog_screen_release(0) drops it, and the
   screen stays black until the program draws. A crash draws its report either way. */
void netlog_screen_hold(void);
void netlog_screen_release(int show);

/* For a program that shows a picture instead of its start-up text (2026-12-14). netlog_screen_keep:
   from here on the text is kept in memory, whatever was done with it before, and the screen is not touched.
   netlog_screen_show: what was kept, and all that follows, on the cleared screen in these colours; from any
   thread; sets the display's mode first if this program has not. Nothing if no text is being kept. */
void netlog_screen_keep(void);
void netlog_screen_show(unsigned int background, unsigned int foreground);

/* Prints how much heap there is and whether a 1 MB malloc works. */
void netlog_heap(void);

#endif
