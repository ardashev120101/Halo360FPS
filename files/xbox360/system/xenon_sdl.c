/*
XENON_SDL.C

Halo 360 FPS: the SDL functions the platform layer calls, for the Xbox 360
build (libxenon), which has no SDL. GENERATED of the
Halo 360 FPS project from SDL's own headers; change the generator, not this.

There is no window, no events, no SDL audio, no SDL game controller: those
calls fail as SDL says they fail, and the layer's own paths for "no display"
and "no sound device" carry on (the null renderer, the silent clock). Time,
atomic values, errors and files have real answers here. A function that only
fails logs its name the first time it is called.
*/

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int rmdir(const char *path);
void xenon_poll(void);

static char xenon_sdl_error[256];

/* the controllers: libraries/xenon-controllers/src/pads.h, whose axes and buttons have
SDL's numbers. A gamepad's handle is the address of its byte here */
int pads_present(int pad);
int xenon_input_axis(int pad, int axis);   /* (pads_axis, and the time of it for HALO_XENON_LAG: xenon_input.c) */
int pads_button(int pad, int button);
void pads_vibrate(int pad, unsigned int left, unsigned int right, unsigned int milliseconds);
static char xenon_sdl_gamepads[4];

/* the game's gamepad 0 to 3 of a handle, -1 if it is not one of ours */
static int xenon_sdl_gamepad_of(SDL_Gamepad *gamepad)
{
	char *at = (char *)gamepad;

	return at >= xenon_sdl_gamepads && at < xenon_sdl_gamepads + 4 ? (int)(at - xenon_sdl_gamepads) : -1;
}

/* (the status line of a run names the last SDL function each thread called: xenon_threads.c) */
extern const char *volatile xenon_where[6];

static void xenon_sdl_where(const char *name)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	if (id < 6)
		xenon_where[id] = name;
}

static Uint64 xenon_sdl_nanoseconds(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (Uint64)now.tv_sec * 1000000000ULL + (Uint64)now.tv_nsec;
}

static void xenon_sdl_missing(const char *name, char *said)
{
	if (!*said)
	{
		*said = 1;
		printf("xenon: SDL: %s was called; there is none on the console\n", name);
	}
	snprintf(xenon_sdl_error, sizeof(xenon_sdl_error), "%s: not available on the console", name);
}

int SDL_AddAtomicInt(SDL_AtomicInt *a, int v)
{
	xenon_sdl_where("SDL_AddAtomicInt"); return __atomic_fetch_add(&a->value, v, __ATOMIC_SEQ_CST);
}

bool SDL_AddSurfaceAlternateImage(SDL_Surface *surface, SDL_Surface *image)
{
	xenon_sdl_where("SDL_AddSurfaceAlternateImage"); static char said; xenon_sdl_missing("SDL_AddSurfaceAlternateImage", &said); return false;
}

SDL_JoystickID SDL_AttachVirtualJoystick(const SDL_VirtualJoystickDesc *desc)
{
	xenon_sdl_where("SDL_AttachVirtualJoystick"); static char said; xenon_sdl_missing("SDL_AttachVirtualJoystick", &said); return (SDL_JoystickID)0;
}

void SDL_CloseGamepad(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_CloseGamepad"); 
}

bool SDL_CloseIO(SDL_IOStream *context)
{
	xenon_sdl_where("SDL_CloseIO"); static char said; xenon_sdl_missing("SDL_CloseIO", &said); return false;
}

SDL_Cursor * SDL_CreateColorCursor(SDL_Surface *surface, int hot_x, int hot_y)
{
	xenon_sdl_where("SDL_CreateColorCursor"); static char said; xenon_sdl_missing("SDL_CreateColorCursor", &said); return NULL;
}

bool SDL_CreateDirectory(const char *path)
{
	xenon_sdl_where("SDL_CreateDirectory"); struct stat status; if (!stat(path, &status)) return S_ISDIR(status.st_mode); return mkdir(path, 0777) == 0;
}

SDL_PropertiesID SDL_CreateProperties(void)
{
	xenon_sdl_where("SDL_CreateProperties"); static char said; xenon_sdl_missing("SDL_CreateProperties", &said); return (SDL_PropertiesID)0;
}

SDL_Renderer * SDL_CreateRenderer(SDL_Window *window, const char *name)
{
	xenon_sdl_where("SDL_CreateRenderer"); static char said; xenon_sdl_missing("SDL_CreateRenderer", &said); return NULL;
}

SDL_Surface * SDL_CreateSurface(int width, int height, SDL_PixelFormat format)
{
	xenon_sdl_where("SDL_CreateSurface"); static char said; xenon_sdl_missing("SDL_CreateSurface", &said); return NULL;
}

SDL_Window * SDL_CreateWindow(const char *title, int w, int h, SDL_WindowFlags flags)
{
	xenon_sdl_where("SDL_CreateWindow"); static char said; xenon_sdl_missing("SDL_CreateWindow", &said); return NULL;
}

bool SDL_CursorVisible(void)
{
	xenon_sdl_where("SDL_CursorVisible"); return false;
}

void SDL_Delay(Uint32 ms)
{
	xenon_sdl_where("SDL_Delay"); struct timespec t = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L }; nanosleep(&t, NULL);
}

void SDL_DelayPrecise(Uint64 ns)
{
	xenon_sdl_where("SDL_DelayPrecise"); struct timespec t = { (time_t)(ns / 1000000000ULL), (long)(ns % 1000000000ULL) }; nanosleep(&t, NULL);
}

void SDL_DestroyAudioStream(SDL_AudioStream *stream)
{
	xenon_sdl_where("SDL_DestroyAudioStream"); static char said; xenon_sdl_missing("SDL_DestroyAudioStream", &said); 
}

void SDL_DestroyCursor(SDL_Cursor *cursor)
{
	xenon_sdl_where("SDL_DestroyCursor"); static char said; xenon_sdl_missing("SDL_DestroyCursor", &said); 
}

void SDL_DestroyProperties(SDL_PropertiesID props)
{
	xenon_sdl_where("SDL_DestroyProperties"); static char said; xenon_sdl_missing("SDL_DestroyProperties", &said); 
}

void SDL_DestroyRenderer(SDL_Renderer *renderer)
{
	xenon_sdl_where("SDL_DestroyRenderer"); static char said; xenon_sdl_missing("SDL_DestroyRenderer", &said); 
}

void SDL_DestroySurface(SDL_Surface *surface)
{
	xenon_sdl_where("SDL_DestroySurface"); static char said; xenon_sdl_missing("SDL_DestroySurface", &said); 
}

void SDL_DestroyWindow(SDL_Window *window)
{
	xenon_sdl_where("SDL_DestroyWindow"); static char said; xenon_sdl_missing("SDL_DestroyWindow", &said); 
}

SDL_Surface * SDL_DuplicateSurface(SDL_Surface *surface)
{
	xenon_sdl_where("SDL_DuplicateSurface"); static char said; xenon_sdl_missing("SDL_DuplicateSurface", &said); return NULL;
}

SDL_GLContext SDL_GL_CreateContext(SDL_Window *window)
{
	xenon_sdl_where("SDL_GL_CreateContext"); static char said; xenon_sdl_missing("SDL_GL_CreateContext", &said); return (SDL_GLContext)0;
}

SDL_FunctionPointer SDL_GL_GetProcAddress(const char *proc)
{
	xenon_sdl_where("SDL_GL_GetProcAddress"); static char said; xenon_sdl_missing("SDL_GL_GetProcAddress", &said); return (SDL_FunctionPointer)0;
}

bool SDL_GL_MakeCurrent(SDL_Window *window, SDL_GLContext context)
{
	xenon_sdl_where("SDL_GL_MakeCurrent"); static char said; xenon_sdl_missing("SDL_GL_MakeCurrent", &said); return false;
}

bool SDL_GL_SetAttribute(SDL_GLAttr attr, int value)
{
	xenon_sdl_where("SDL_GL_SetAttribute"); static char said; xenon_sdl_missing("SDL_GL_SetAttribute", &said); return false;
}

bool SDL_GL_SetSwapInterval(int interval)
{
	xenon_sdl_where("SDL_GL_SetSwapInterval"); static char said; xenon_sdl_missing("SDL_GL_SetSwapInterval", &said); return false;
}

bool SDL_GL_SwapWindow(SDL_Window *window)
{
	xenon_sdl_where("SDL_GL_SwapWindow"); static char said; xenon_sdl_missing("SDL_GL_SwapWindow", &said); return false;
}

int SDL_GetAtomicInt(SDL_AtomicInt *a)
{
	xenon_sdl_where("SDL_GetAtomicInt"); return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST);
}

bool SDL_GetAudioDeviceFormat(SDL_AudioDeviceID devid, SDL_AudioSpec *spec, int *sample_frames)
{
	xenon_sdl_where("SDL_GetAudioDeviceFormat"); static char said; xenon_sdl_missing("SDL_GetAudioDeviceFormat", &said); return false;
}

const char * SDL_GetAudioDeviceName(SDL_AudioDeviceID devid)
{
	xenon_sdl_where("SDL_GetAudioDeviceName"); static char said; xenon_sdl_missing("SDL_GetAudioDeviceName", &said); return NULL;
}

SDL_AudioDeviceID * SDL_GetAudioPlaybackDevices(int *count)
{
	xenon_sdl_where("SDL_GetAudioPlaybackDevices"); static char said; xenon_sdl_missing("SDL_GetAudioPlaybackDevices", &said); return NULL;
}

SDL_AudioDeviceID * SDL_GetAudioRecordingDevices(int *count)
{
	xenon_sdl_where("SDL_GetAudioRecordingDevices"); static char said; xenon_sdl_missing("SDL_GetAudioRecordingDevices", &said); return NULL;
}

const char * SDL_GetBasePath(void)
{
	xenon_sdl_where("SDL_GetBasePath"); return "./";
}

bool SDL_GetBooleanProperty(SDL_PropertiesID props, const char *name, bool default_value)
{
	xenon_sdl_where("SDL_GetBooleanProperty"); return default_value;
}

char * SDL_GetClipboardText(void)
{
	xenon_sdl_where("SDL_GetClipboardText"); static char said; xenon_sdl_missing("SDL_GetClipboardText", &said); return NULL;
}

bool SDL_GetClosestFullscreenDisplayMode(SDL_DisplayID displayID, int w, int h, float refresh_rate, bool include_high_density_modes, SDL_DisplayMode *closest)
{
	xenon_sdl_where("SDL_GetClosestFullscreenDisplayMode"); static char said; xenon_sdl_missing("SDL_GetClosestFullscreenDisplayMode", &said); return false;
}

const SDL_DisplayMode * SDL_GetCurrentDisplayMode(SDL_DisplayID displayID)
{
	xenon_sdl_where("SDL_GetCurrentDisplayMode"); static char said; xenon_sdl_missing("SDL_GetCurrentDisplayMode", &said); return NULL;
}

SDL_ThreadID SDL_GetCurrentThreadID(void)
{
	xenon_sdl_where("SDL_GetCurrentThreadID"); return (SDL_ThreadID)pthread_self();
}

bool SDL_GetCurrentTime(SDL_Time *ticks)
{
	xenon_sdl_where("SDL_GetCurrentTime"); struct timespec t; clock_gettime(CLOCK_REALTIME, &t); if (ticks) *ticks = (SDL_Time)t.tv_sec * 1000000000LL + t.tv_nsec; return true;
}

SDL_Cursor * SDL_GetDefaultCursor(void)
{
	xenon_sdl_where("SDL_GetDefaultCursor"); return NULL;
}

const SDL_DisplayMode * SDL_GetDesktopDisplayMode(SDL_DisplayID displayID)
{
	xenon_sdl_where("SDL_GetDesktopDisplayMode"); static char said; xenon_sdl_missing("SDL_GetDesktopDisplayMode", &said); return NULL;
}

SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *window)
{
	xenon_sdl_where("SDL_GetDisplayForWindow"); static char said; xenon_sdl_missing("SDL_GetDisplayForWindow", &said); return (SDL_DisplayID)0;
}

bool SDL_GetDisplayUsableBounds(SDL_DisplayID displayID, SDL_Rect *rect)
{
	xenon_sdl_where("SDL_GetDisplayUsableBounds"); static char said; xenon_sdl_missing("SDL_GetDisplayUsableBounds", &said); return false;
}

const char * SDL_GetError(void)
{
	return xenon_sdl_error;
}

float SDL_GetFloatProperty(SDL_PropertiesID props, const char *name, float default_value)
{
	xenon_sdl_where("SDL_GetFloatProperty"); return default_value;
}

SDL_DisplayMode ** SDL_GetFullscreenDisplayModes(SDL_DisplayID displayID, int *count)
{
	xenon_sdl_where("SDL_GetFullscreenDisplayModes"); static char said; xenon_sdl_missing("SDL_GetFullscreenDisplayModes", &said); return NULL;
}

Sint16 SDL_GetGamepadAxis(SDL_Gamepad *gamepad, SDL_GamepadAxis axis)
{
	xenon_sdl_where("SDL_GetGamepadAxis"); int at = xenon_sdl_gamepad_of(gamepad); return at >= 0 ? (Sint16)xenon_input_axis(at, (int)axis) : 0;
}

bool SDL_GetGamepadButton(SDL_Gamepad *gamepad, SDL_GamepadButton button)
{
	xenon_sdl_where("SDL_GetGamepadButton"); int at = xenon_sdl_gamepad_of(gamepad); return at >= 0 && pads_button(at, (int)button);
}

SDL_Gamepad * SDL_GetGamepadFromID(SDL_JoystickID instance_id)
{
	xenon_sdl_where("SDL_GetGamepadFromID"); return instance_id >= 1 && instance_id <= 4 && pads_present((int)instance_id - 1) ? (SDL_Gamepad *)&xenon_sdl_gamepads[instance_id - 1] : NULL;
}

SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadID"); int at = xenon_sdl_gamepad_of(gamepad); return at >= 0 ? (SDL_JoystickID)(at + 1) : 0;
}

const char * SDL_GetGamepadName(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadName"); return "Xbox 360 Controller";
}

const char * SDL_GetGamepadPath(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadPath"); static char said; xenon_sdl_missing("SDL_GetGamepadPath", &said); return NULL;
}

Uint16 SDL_GetGamepadProduct(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadProduct"); static char said; xenon_sdl_missing("SDL_GetGamepadProduct", &said); return (Uint16)0;
}

const char * SDL_GetGamepadStringForType(SDL_GamepadType type)
{
	xenon_sdl_where("SDL_GetGamepadStringForType"); static char said; xenon_sdl_missing("SDL_GetGamepadStringForType", &said); return NULL;
}

SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadType"); return SDL_GAMEPAD_TYPE_XBOX360;
}

Uint16 SDL_GetGamepadVendor(SDL_Gamepad *gamepad)
{
	xenon_sdl_where("SDL_GetGamepadVendor"); static char said; xenon_sdl_missing("SDL_GetGamepadVendor", &said); return (Uint16)0;
}

SDL_JoystickID * SDL_GetGamepads(int *count)
{
	xenon_sdl_where("SDL_GetGamepads"); SDL_JoystickID *ids; int at, found = 0; if (count) *count = 0; ids = malloc(5 * sizeof(*ids)); if (!ids) return NULL; for (at = 0; at < 4; at++) if (pads_present(at)) ids[found++] = (SDL_JoystickID)(at + 1); ids[found] = 0; if (!found) { free(ids); return NULL; } if (count) *count = found; return ids;
}

bool SDL_GetHintBoolean(const char *name, bool default_value)
{
	xenon_sdl_where("SDL_GetHintBoolean"); return default_value;
}

SDL_Keycode SDL_GetKeyFromScancode(SDL_Scancode scancode, SDL_Keymod modstate, bool key_event)
{
	xenon_sdl_where("SDL_GetKeyFromScancode"); static char said; xenon_sdl_missing("SDL_GetKeyFromScancode", &said); return (SDL_Keycode)0;
}

SDL_Window * SDL_GetKeyboardFocus(void)
{
	xenon_sdl_where("SDL_GetKeyboardFocus"); return NULL;
}

bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info)
{
	xenon_sdl_where("SDL_GetPathInfo"); struct stat status; if (stat(path, &status)) return false; if (info) { info->type = S_ISDIR(status.st_mode) ? SDL_PATHTYPE_DIRECTORY : SDL_PATHTYPE_FILE; info->size = (Uint64)status.st_size; info->create_time = info->modify_time = info->access_time = (SDL_Time)status.st_mtime * 1000000000LL; } return true;
}

SDL_DisplayID SDL_GetPrimaryDisplay(void)
{
	xenon_sdl_where("SDL_GetPrimaryDisplay"); static char said; xenon_sdl_missing("SDL_GetPrimaryDisplay", &said); return (SDL_DisplayID)0;
}

SDL_Scancode SDL_GetScancodeFromName(const char *name)
{
	xenon_sdl_where("SDL_GetScancodeFromName"); static char said; xenon_sdl_missing("SDL_GetScancodeFromName", &said); return (SDL_Scancode)0;
}

const char * SDL_GetScancodeName(SDL_Scancode scancode)
{
	xenon_sdl_where("SDL_GetScancodeName"); static char said; xenon_sdl_missing("SDL_GetScancodeName", &said); return NULL;
}

Uint64 SDL_GetTicks(void)
{
	return xenon_sdl_nanoseconds() / 1000000ULL;
}

Uint64 SDL_GetTicksNS(void)
{
	return xenon_sdl_nanoseconds();
}

SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *window)
{
	xenon_sdl_where("SDL_GetWindowFlags"); static char said; xenon_sdl_missing("SDL_GetWindowFlags", &said); return (SDL_WindowFlags)0;
}

float SDL_GetWindowPixelDensity(SDL_Window *window)
{
	xenon_sdl_where("SDL_GetWindowPixelDensity"); static char said; xenon_sdl_missing("SDL_GetWindowPixelDensity", &said); return (float)0;
}

SDL_PropertiesID SDL_GetWindowProperties(SDL_Window *window)
{
	xenon_sdl_where("SDL_GetWindowProperties"); static char said; xenon_sdl_missing("SDL_GetWindowProperties", &said); return (SDL_PropertiesID)0;
}

bool SDL_GetWindowSize(SDL_Window *window, int *w, int *h)
{
	xenon_sdl_where("SDL_GetWindowSize"); static char said; xenon_sdl_missing("SDL_GetWindowSize", &said); return false;
}

bool SDL_GetWindowSizeInPixels(SDL_Window *window, int *w, int *h)
{
	xenon_sdl_where("SDL_GetWindowSizeInPixels"); static char said; xenon_sdl_missing("SDL_GetWindowSizeInPixels", &said); return false;
}

char ** SDL_GlobDirectory(const char *path, const char *pattern, SDL_GlobFlags flags, int *count)
{
	xenon_sdl_where("SDL_GlobDirectory"); static char said; xenon_sdl_missing("SDL_GlobDirectory", &said); return NULL;
}

bool SDL_HasScreenKeyboardSupport(void)
{
	xenon_sdl_where("SDL_HasScreenKeyboardSupport"); return false;
}

bool SDL_HideCursor(void)
{
	xenon_sdl_where("SDL_HideCursor"); return false;
}

SDL_IOStream * SDL_IOFromConstMem(const void *mem, size_t size)
{
	xenon_sdl_where("SDL_IOFromConstMem"); static char said; xenon_sdl_missing("SDL_IOFromConstMem", &said); return NULL;
}

SDL_IOStream * SDL_IOFromFile(const char *file, const char *mode)
{
	xenon_sdl_where("SDL_IOFromFile"); static char said; xenon_sdl_missing("SDL_IOFromFile", &said); return NULL;
}

bool SDL_Init(SDL_InitFlags flags)
{
	xenon_sdl_where("SDL_Init"); return true;
}

void * SDL_LoadFile(const char *file, size_t *datasize)
{
	xenon_sdl_where("SDL_LoadFile"); FILE *in = fopen(file, "rb"); long size; char *data; if (datasize) *datasize = 0; if (!in) return NULL; fseek(in, 0, SEEK_END); size = ftell(in); fseek(in, 0, SEEK_SET); data = size >= 0 ? malloc((size_t)size + 1) : NULL; if (data && fread(data, 1, (size_t)size, in) != (size_t)size) { free(data); data = NULL; } fclose(in); if (data) { data[size] = 0; if (datasize) *datasize = (size_t)size; } return data;
}

SDL_Surface * SDL_LoadPNG_IO(SDL_IOStream *src, bool closeio)
{
	xenon_sdl_where("SDL_LoadPNG_IO"); static char said; xenon_sdl_missing("SDL_LoadPNG_IO", &said); return NULL;
}

SDL_AudioStream * SDL_OpenAudioDeviceStream(SDL_AudioDeviceID devid, const SDL_AudioSpec *spec, SDL_AudioStreamCallback callback, void *userdata)
{
	xenon_sdl_where("SDL_OpenAudioDeviceStream"); static char said; xenon_sdl_missing("SDL_OpenAudioDeviceStream", &said); return NULL;
}

SDL_Gamepad * SDL_OpenGamepad(SDL_JoystickID instance_id)
{
	xenon_sdl_where("SDL_OpenGamepad"); return instance_id >= 1 && instance_id <= 4 && pads_present((int)instance_id - 1) ? (SDL_Gamepad *)&xenon_sdl_gamepads[instance_id - 1] : NULL;
}

SDL_Joystick * SDL_OpenJoystick(SDL_JoystickID instance_id)
{
	xenon_sdl_where("SDL_OpenJoystick"); static char said; xenon_sdl_missing("SDL_OpenJoystick", &said); return NULL;
}

bool SDL_OpenURL(const char *url)
{
	xenon_sdl_where("SDL_OpenURL"); static char said; xenon_sdl_missing("SDL_OpenURL", &said); return false;
}

bool SDL_PollEvent(SDL_Event *event)
{
	xenon_sdl_where("SDL_PollEvent"); xenon_poll(); return false;
}

void SDL_PumpEvents(void)
{
	xenon_sdl_where("SDL_PumpEvents"); xenon_poll();
}

bool SDL_PushEvent(SDL_Event *event)
{
	xenon_sdl_where("SDL_PushEvent"); return false;
}

bool SDL_PutAudioStreamData(SDL_AudioStream *stream, const void *buf, int len)
{
	xenon_sdl_where("SDL_PutAudioStreamData"); static char said; xenon_sdl_missing("SDL_PutAudioStreamData", &said); return false;
}

size_t SDL_ReadIO(SDL_IOStream *context, void *ptr, size_t size)
{
	xenon_sdl_where("SDL_ReadIO"); static char said; xenon_sdl_missing("SDL_ReadIO", &said); return (size_t)0;
}

bool SDL_RemovePath(const char *path)
{
	xenon_sdl_where("SDL_RemovePath"); struct stat status; if (stat(path, &status)) return true; return (S_ISDIR(status.st_mode) ? rmdir(path) : unlink(path)) == 0;
}

bool SDL_RenamePath(const char *oldpath, const char *newpath)
{
	xenon_sdl_where("SDL_RenamePath"); return rename(oldpath, newpath) == 0;
}

bool SDL_RenderClear(SDL_Renderer *renderer)
{
	xenon_sdl_where("SDL_RenderClear"); static char said; xenon_sdl_missing("SDL_RenderClear", &said); return false;
}

bool SDL_RenderDebugText(SDL_Renderer *renderer, float x, float y, const char *str)
{
	xenon_sdl_where("SDL_RenderDebugText"); static char said; xenon_sdl_missing("SDL_RenderDebugText", &said); return false;
}

bool SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_FRect *rect)
{
	xenon_sdl_where("SDL_RenderFillRect"); static char said; xenon_sdl_missing("SDL_RenderFillRect", &said); return false;
}

bool SDL_RenderPresent(SDL_Renderer *renderer)
{
	xenon_sdl_where("SDL_RenderPresent"); static char said; xenon_sdl_missing("SDL_RenderPresent", &said); return false;
}

bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *stream)
{
	xenon_sdl_where("SDL_ResumeAudioStreamDevice"); static char said; xenon_sdl_missing("SDL_ResumeAudioStreamDevice", &said); return false;
}

bool SDL_RumbleGamepad(SDL_Gamepad *gamepad, Uint16 low_frequency_rumble, Uint16 high_frequency_rumble, Uint32 duration_ms)
{
	xenon_sdl_where("SDL_RumbleGamepad"); pads_vibrate(xenon_sdl_gamepad_of(gamepad), low_frequency_rumble, high_frequency_rumble, duration_ms); return true;
}

bool SDL_SaveFile(const char *file, const void *data, size_t datasize)
{
	xenon_sdl_where("SDL_SaveFile"); FILE *to = fopen(file, "wb"); bool ok; if (!to) return false; ok = fwrite(data, 1, datasize, to) == datasize; return fclose(to) == 0 && ok;
}

bool SDL_SavePNG(SDL_Surface *surface, const char *file)
{
	xenon_sdl_where("SDL_SavePNG"); static char said; xenon_sdl_missing("SDL_SavePNG", &said); return false;
}

SDL_Surface * SDL_ScaleSurface(SDL_Surface *surface, int width, int height, SDL_ScaleMode scaleMode)
{
	xenon_sdl_where("SDL_ScaleSurface"); static char said; xenon_sdl_missing("SDL_ScaleSurface", &said); return NULL;
}

Sint64 SDL_SeekIO(SDL_IOStream *context, Sint64 offset, SDL_IOWhence whence)
{
	xenon_sdl_where("SDL_SeekIO"); static char said; xenon_sdl_missing("SDL_SeekIO", &said); return (Sint64)0;
}

int SDL_SetAtomicInt(SDL_AtomicInt *a, int v)
{
	xenon_sdl_where("SDL_SetAtomicInt"); return __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST);
}

bool SDL_SetBooleanProperty(SDL_PropertiesID props, const char *name, bool value)
{
	xenon_sdl_where("SDL_SetBooleanProperty"); static char said; xenon_sdl_missing("SDL_SetBooleanProperty", &said); return false;
}

bool SDL_SetClipboardText(const char *text)
{
	xenon_sdl_where("SDL_SetClipboardText"); static char said; xenon_sdl_missing("SDL_SetClipboardText", &said); return false;
}

bool SDL_SetCursor(SDL_Cursor *cursor)
{
	xenon_sdl_where("SDL_SetCursor"); return false;
}

bool SDL_SetError(const char *fmt, ...)
{
	xenon_sdl_where("SDL_SetError"); va_list arguments; va_start(arguments, fmt); vsnprintf(xenon_sdl_error, sizeof(xenon_sdl_error), fmt, arguments); va_end(arguments); return false;
}

bool SDL_SetHint(const char *name, const char *value)
{
	xenon_sdl_where("SDL_SetHint"); return true;
}

bool SDL_SetJoystickVirtualAxis(SDL_Joystick *joystick, int axis, Sint16 value)
{
	xenon_sdl_where("SDL_SetJoystickVirtualAxis"); static char said; xenon_sdl_missing("SDL_SetJoystickVirtualAxis", &said); return false;
}

bool SDL_SetJoystickVirtualButton(SDL_Joystick *joystick, int button, bool down)
{
	xenon_sdl_where("SDL_SetJoystickVirtualButton"); static char said; xenon_sdl_missing("SDL_SetJoystickVirtualButton", &said); return false;
}

bool SDL_SetNumberProperty(SDL_PropertiesID props, const char *name, Sint64 value)
{
	xenon_sdl_where("SDL_SetNumberProperty"); static char said; xenon_sdl_missing("SDL_SetNumberProperty", &said); return false;
}

bool SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
	xenon_sdl_where("SDL_SetRenderDrawColor"); static char said; xenon_sdl_missing("SDL_SetRenderDrawColor", &said); return false;
}

bool SDL_SetRenderScale(SDL_Renderer *renderer, float scaleX, float scaleY)
{
	xenon_sdl_where("SDL_SetRenderScale"); static char said; xenon_sdl_missing("SDL_SetRenderScale", &said); return false;
}

bool SDL_SetRenderVSync(SDL_Renderer *renderer, int vsync)
{
	xenon_sdl_where("SDL_SetRenderVSync"); static char said; xenon_sdl_missing("SDL_SetRenderVSync", &said); return false;
}

bool SDL_SetWindowFullscreen(SDL_Window *window, bool fullscreen)
{
	xenon_sdl_where("SDL_SetWindowFullscreen"); static char said; xenon_sdl_missing("SDL_SetWindowFullscreen", &said); return false;
}

bool SDL_SetWindowFullscreenMode(SDL_Window *window, const SDL_DisplayMode *mode)
{
	xenon_sdl_where("SDL_SetWindowFullscreenMode"); static char said; xenon_sdl_missing("SDL_SetWindowFullscreenMode", &said); return false;
}

bool SDL_SetWindowIcon(SDL_Window *window, SDL_Surface *icon)
{
	xenon_sdl_where("SDL_SetWindowIcon"); static char said; xenon_sdl_missing("SDL_SetWindowIcon", &said); return false;
}

bool SDL_SetWindowMouseGrab(SDL_Window *window, bool grabbed)
{
	xenon_sdl_where("SDL_SetWindowMouseGrab"); static char said; xenon_sdl_missing("SDL_SetWindowMouseGrab", &said); return false;
}

bool SDL_SetWindowRelativeMouseMode(SDL_Window *window, bool enabled)
{
	xenon_sdl_where("SDL_SetWindowRelativeMouseMode"); static char said; xenon_sdl_missing("SDL_SetWindowRelativeMouseMode", &said); return false;
}

bool SDL_SetWindowSize(SDL_Window *window, int w, int h)
{
	xenon_sdl_where("SDL_SetWindowSize"); static char said; xenon_sdl_missing("SDL_SetWindowSize", &said); return false;
}

bool SDL_ShowCursor(void)
{
	xenon_sdl_where("SDL_ShowCursor"); return false;
}

bool SDL_ShowMessageBox(const SDL_MessageBoxData *messageboxdata, int *buttonid)
{
	xenon_sdl_where("SDL_ShowMessageBox"); static char said; xenon_sdl_missing("SDL_ShowMessageBox", &said); return false;
}

void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void *userdata, SDL_Window *window, const SDL_DialogFileFilter *filters, int nfilters, const char *default_location, bool allow_many)
{
	xenon_sdl_where("SDL_ShowOpenFileDialog"); static char said; xenon_sdl_missing("SDL_ShowOpenFileDialog", &said); 
}

bool SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags flags, const char *title, const char *message, SDL_Window *window)
{
	xenon_sdl_where("SDL_ShowSimpleMessageBox"); static char said; xenon_sdl_missing("SDL_ShowSimpleMessageBox", &said); return false;
}

bool SDL_StartTextInputWithProperties(SDL_Window *window, SDL_PropertiesID props)
{
	xenon_sdl_where("SDL_StartTextInputWithProperties"); static char said; xenon_sdl_missing("SDL_StartTextInputWithProperties", &said); return false;
}

bool SDL_StopTextInput(SDL_Window *window)
{
	xenon_sdl_where("SDL_StopTextInput"); return false;
}

bool SDL_TextInputActive(SDL_Window *window)
{
	xenon_sdl_where("SDL_TextInputActive"); return false;
}

bool SDL_TimeToDateTime(SDL_Time ticks, SDL_DateTime *dt, bool localTime)
{
	xenon_sdl_where("SDL_TimeToDateTime"); time_t seconds = (time_t)(ticks / 1000000000LL); struct tm parts; if (!dt) return false; if (localTime) localtime_r(&seconds, &parts); else gmtime_r(&seconds, &parts); dt->year = parts.tm_year + 1900; dt->month = parts.tm_mon + 1; dt->day = parts.tm_mday; dt->hour = parts.tm_hour; dt->minute = parts.tm_min; dt->second = parts.tm_sec; dt->nanosecond = (int)(ticks % 1000000000LL); dt->day_of_week = parts.tm_wday; dt->utc_offset = 0; return true;
}

void SDL_WarpMouseInWindow(SDL_Window *window, float x, float y)
{
	xenon_sdl_where("SDL_WarpMouseInWindow"); static char said; xenon_sdl_missing("SDL_WarpMouseInWindow", &said); 
}

void SDL_free(void *mem)
{
	free(mem);
}
