/* Apple's file layer on 1.3, bound in apple.ld, as the core and the crash handler use it. Files are C++ objects: open
 * returns a pointer to one, or a small negative error, and read, write and close take the pointer. Paths are
 * volume-relative, with backslashes and no leading separator, on volume 0, the data volume. */

#ifndef FILES_H
#define FILES_H

extern void *apple_open(int volume, const char *path, int mode, unsigned block_bytes);
extern int apple_read(void *file, void *buf, unsigned len);
extern int apple_write(void *file, const void *buf, unsigned len);
extern int apple_close(void *file);
extern int apple_remove(const char *path, int volume);

#define DATA_VOLUME 0
/* What Apple passes for the block size of every file it opens. */
#define FILE_BLOCK_BYTES 0x400
#define OPEN_READ 1
#define OPEN_WRITE 2

/* Apple's errors are small negative numbers; anything else but 0 is an object. */
static inline int file_error(void *file) { return !file ? -1 : (int)file < 0 ? (int)file : 0; }

static inline void *file_open(const char *path, int mode)
{
    return apple_open(DATA_VOLUME, path, mode, FILE_BLOCK_BYTES);
}

/* Opens a file to write it whole. Opening to write keeps the file's old bytes past what is written, so the old file
 * goes first; a file that isn't there is no error. */
static inline void *file_create(const char *path)
{
    apple_remove(path, DATA_VOLUME);
    return file_open(path, OPEN_WRITE);
}

#endif
