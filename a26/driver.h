/*
 * driver.h - CDFJ driver selection: the original driver (bundled) or
 * Open CDFJ (installed by the user, see docs/drivers.md).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_DRIVER_H
#define A26_DRIVER_H
#include <stddef.h>

#define DRIVER_SIZE 2048

typedef struct {
    int open;                  /* 1 = Open CDFJ (identification block at 0x740) */
    int version;               /* Open CDFJ: 0x0102 for 1.0.2; original: 0 */
    unsigned extra_ram;        /* Open CDFJ: free ARM RAM start, size below */
    unsigned extra_size;
} driver_info;

/* Checks a 2048-byte driver image; returns 0 and fills info, or -1 with err. */
int driver_identify(const unsigned char *img, size_t len, driver_info *info, char *err, size_t errlen);
/* Path of the driver a project uses: "original", "open" or a file
 * (driver_file). Returns 0 and the path, or -1 with instructions in err. */
int driver_resolve(const char *driver, const char *driver_file, char *path, size_t pathlen, char *err, size_t errlen);
/* Where `a26 driver install` puts Open CDFJ: ~/.local/share/a26/drivers */
const char *driver_user_dir(void);
/* a26 driver list | install <file> | info <rom> | swap <rom> --to open|original [-o out] */
int cmd_driver(int argc, char **argv);

#endif
