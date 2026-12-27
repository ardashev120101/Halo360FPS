/*
HALO_VERSION.H

Halo 360 FPS: the build's version, such as "0.5.182+" (halo_version.c).
*/

#ifndef __HALO_VERSION_H
#define __HALO_VERSION_H

/* the version and build number, with a trailing + when the source had
uncommitted changes: "0.5.182+" */
char const *halo_version_short(void);

/* the same with both commits and the time it was built:
"Halo 360 FPS 0.5.182+ (repo 9d4f016, game af8ab6c2, built 2026-12-02 10:15)" */
char const *halo_version_long(void);

#endif
