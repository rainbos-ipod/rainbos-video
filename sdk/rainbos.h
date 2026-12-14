/* The RainbOS Video extension interface. An extension includes this header, binds Apple's functions through the
 * symbol file apple.ld, and is packed by rainbos-tools' build_ext.py into a container the core loads at boot.
 *
 * The API keeps one version scale on every model (ticket 0181), and each model's core provides as much of it as it
 * has. The struct below holds every entry through API 1.8 in the 4G mono's order; RAINBOS_API_MINOR is the highest
 * version whose entries the Video's core all provides. An entry past it answers as if its table were full (0 or
 * -1) and logs, so the loader refuses extensions built for a newer minor and the installer can tell from the
 * manifest's `api`. */

#ifndef RAINBOS_H
#define RAINBOS_H

#define RAINBOS_API_MAJOR 1
#define RAINBOS_API_MINOR 8

typedef unsigned int rainbos_u32;

/* A global ID as bytecode and menu action words name it. */
#define RAINBOS_TAG_ID(id) ((((rainbos_u32)(id)) << 2) | 2)

/* A function the script engine calls, as Apple calls its own C functions: the receiver, the argument count, the
 * arguments as VM values, and a slot for the result that holds nil. Integers are (n << 1) | 1, IDs (id << 2) | 2. */
typedef int (*rainbos_function)(rainbos_u32 receiver, rainbos_u32 nargs, rainbos_u32 *argv, rainbos_u32 *result);

/* A setting's value, as the ID of the string to show for it: one of Apple's, such as RAINBOS_STR_ON, or one the
 * extension registered. 0 shows nothing. */
typedef unsigned (*rainbos_value)(void);

/* Apple's On and Off, translated in every language. */
#define RAINBOS_STR_ON 0x602e
#define RAINBOS_STR_OFF 0x602f

/* The value ID of the arrow Settings' rows that open a list show: About's, a 'BMap' with no 'Str '. */
#define RAINBOS_VALUE_ARROW 0x5ecc

/* The value IDs of Apple's Settings items, which add_setting's `after` names. The Video has Volume Limit,
 * Brightness, Compilations and Radio Region where the 4G mono has Contrast. */
#define RAINBOS_SETTING_SHUFFLE 0x6057
#define RAINBOS_SETTING_REPEAT 0x605b
#define RAINBOS_SETTING_VOLUME_LIMIT 0x604f
#define RAINBOS_SETTING_BACKLIGHT 0x6031
#define RAINBOS_SETTING_BRIGHTNESS 0x6055
#define RAINBOS_SETTING_AUDIOBOOKS 0x6044
#define RAINBOS_SETTING_EQ 0x605f
#define RAINBOS_SETTING_COMPILATIONS 0x60b9
#define RAINBOS_SETTING_SOUND_CHECK 0x60b7
#define RAINBOS_SETTING_CLICKER 0x6088

/* Keys, for Apple's key natives in apple.ld: a phase and the code of a click wheel button. Play, Menu and Select are
 * 3.1.1's on 1.3 too (Artists' on-enter, function 4202, binds (3, 0x10), (3, 0x6e), (3, 0x6f) and (2, 0x6f));
 * Previous and Next are 3.1.1's codes, not checked on 1.3. */
#define RAINBOS_KEY_DOWN 0
#define RAINBOS_KEY_REPEAT 1
#define RAINBOS_KEY_HOLD 2
#define RAINBOS_KEY_UP 3
#define RAINBOS_KEY_PLAY 0x10
#define RAINBOS_KEY_PREVIOUS 0x59
#define RAINBOS_KEY_NEXT 0x5a
#define RAINBOS_KEY_MENU 0x6e
#define RAINBOS_KEY_SELECT 0x6f

/* API 1.3. A list an extension shows on one of Apple's list screens, as Artists shows its list: a title, rows of text
 * with Apple's arrow, Select and Menu. The core keeps the pointer while the list is open. */
struct rainbos_list {
    /* The title's string ID, from register_string or register_value. */
    unsigned title;
    unsigned rows;
    /* The row's text, zero-terminated UTF-8. Apple draws it before it asks for another row, so one buffer will do. */
    const char *(*row_text)(unsigned row);
    /* Select on a row, or 0. It may call redraw_row or close_list. */
    void (*choose)(unsigned row);
    /* The list has gone, by Menu, close_list or any other way out; or 0. */
    void (*closed)(void);
};

/* API 1.6. An audio stage: the core runs it on each output slot, `count` stereo frames at `frames`, each a word with
 * the left 16-bit sample in its low half and the right in its high half, final at the output rate after Apple's EQ,
 * on the CPU's output worker; the stage works on them in place. Returning nonzero ends the chain for the slot: each
 * stage after it is called with `count` 0, so that one that keeps a history of the signal can drop it. */
typedef int (*rainbos_audio)(rainbos_u32 *frames, rainbos_u32 count);

/* Where the project's stages run in the chain, lowest first: what changes the sound before Mono Audio makes it one
 * signal, and what spreads it between the ears after. */
#define RAINBOS_AUDIO_MONO 50
#define RAINBOS_AUDIO_CROSSFEED 60

/* API 1.8. A row of Options, the list holding Select on a row of one of Apple's music lists opens: a song, an album,
 * an artist, an episode or a book. The core passes the manager and the row as Apple's add to On-The-Go,
 * apple_hold_add, gets them: on the Video, 1.3's browser (0xadbb8's first argument, where 3.1.1 passes the music
 * manager), and the row of the browse list, or -1 for the album or artist chosen in its list. */
struct rainbos_option {
    /* The row's text, zero-terminated UTF-8, or 0 when the option does not apply to the held row. The core asks when
     * Select is held, and again as the row draws. */
    const char *(*text)(rainbos_u32 manager, int row);
    /* Select on the row. Returns 0 once done, having closed Options with close_list or opened a list over it with
     * open_list, as the option needs; or nonzero for a failure, and the row reads Unavailable until Options closes.
     * apple_hold_add called from here adds to On-The-Go as stock does. */
    int (*choose)(rainbos_u32 manager, int row);
};

/* Where the project's options show in Options, lowest first. */
#define RAINBOS_OPTION_UP_NEXT 10
#define RAINBOS_OPTION_CHAPTERS 40

/* The services the core gives an extension. Within a major version entries are only ever added at the end, in the
 * same order as on every model. */
struct rainbos_api {
    unsigned short major, minor;
    /* Adds a line to RainbOS\load.txt. */
    void (*log)(const char *line);
    /* Gives fn a global ID that bytecode and menu action words can name, as RAINBOS_TAG_ID(id). Returns the ID, or 0
     * when the core's table is full. On the Video the IDs start at 0x1400, above 1.3's last, 5092. */
    unsigned (*register_function)(rainbos_function fn);
    /* Replaces the word at an image offset if it holds expect. Returns 0, or -1 and logs if it does not. */
    int (*patch_word)(rainbos_u32 offset, rainbos_u32 expect, rainbos_u32 value);
    /* API 1.1. Gives text, zero-terminated UTF-8 as Apple's own strings are, a string ID that menu items and screen
     * titles can name; Apple's resource lookup then answers 'Str ' for the ID with text, in every language. The
     * core keeps the pointer, so text must not change or go away. Returns the ID, or 0 when the core's table is
     * full. */
    unsigned (*register_string)(const char *text);
    /* API 1.1. Adds an item to the Menu resource `menu` when boot builds that menu: a copy of the first item whose
     * action word is `after`, placed after it, with the action word `action` and the label string `label`. Items
     * added after the same item keep the order they were added in. Call it from rainbos_init. Returns 0, or -1 and
     * logs when the core's table is full. */
    int (*add_menu_item)(unsigned menu, rainbos_u32 after, rainbos_u32 action, unsigned label);
    /* API 1.2. Gives a string ID whose text changes: at every lookup the core calls value and answers with the
     * text of the string ID it returns, in the chosen language if it is Apple's. A Settings item shows its value
     * this way. Returns the ID, or 0 when the core's table is full. */
    unsigned (*register_value)(rainbos_value value);
    /* API 1.2. Adds a Settings item when boot builds Settings: a copy of the item whose value ID is `after`, one of
     * the RAINBOS_SETTING_ IDs, placed after it, with the action word `action`, the label string `label`, and the
     * value ID `value` from register_value, whose text the item shows on its right. Selecting the item runs the
     * action; Apple then redraws the row, so the new value shows. Call it from rainbos_init. Returns 0, or -1 and
     * logs when the core's table is full. */
    int (*add_setting)(unsigned after, rainbos_u32 action, unsigned label, unsigned value);
    /* API 1.3. Opens a list over the screen showing, from a menu item's action, from a hook on a key's path, such
     * or from the open list's choose or an option's: Apple pushes the list's screen when the action or the key's
     * handler returns. A list opened from the open list goes over it, up to 8 deep, and Menu comes back to that list
     * with its rows and highlight; a list opened from elsewhere closes the open ones. Menu goes back to the screen
     * it opened over. Returns 0, or -1 when Apple's screen objects are not there or the lists are 8 deep. */
    int (*open_list)(const struct rainbos_list *list);
    /* API 1.3. Asks for a row's text again and redraws it, with the highlight where it is. */
    void (*redraw_row)(unsigned row);
    /* API 1.3. Closes the open list as Menu does: the list it opened from, if any, shows again. */
    void (*close_list)(void);
    /* API 1.4. Allocates bytes from Apple's heap and counts them against the extension that calls it, as the heap
     * it holds and the most it has held, in the core's report. Returns the block, word-aligned, or 0 when the heap
     * has no room. The core tells which extension asked by the address the call returns to, so call it from the
     * extension's own code. Memory taken with Apple's allocator directly is not counted. */
    void *(*alloc)(rainbos_u32 bytes);
    /* API 1.4. Gives back a block from alloc; 0 does nothing. */
    void (*free)(void *block);
    /* API 1.5. Makes Apple's resource lookup answer `data` for the resource `type` and `id`, such as 'View' 0x3302,
     * where it answers `stock`. Read `stock` with apple_resource, which answers with what an extension that loaded
     * earlier replaced it with, if one did, and check the bytes the change relies on first; give 0 to add a resource
     * under an ID nothing answers. The core refuses, logs and returns -1 when the lookup does not answer `stock`
     * now or its table of 32 is full; otherwise it returns 0. The core keeps the pointer, so data must not change or
     * go away. Call it from rainbos_init: Apple reads most resources when boot builds its screens, after the
     * extensions load. */
    int (*replace_resource)(rainbos_u32 type, int id, const void *stock, const void *data);
    /* API 1.6. Adds an audio stage to the chain at `order`, one of the RAINBOS_AUDIO_ numbers; stages with the same
     * number run in the order they were added. Call it from rainbos_init. Returns 0, or -1 when the core's table of
     * 8 is full. */
    int (*add_audio)(unsigned order, rainbos_audio stage);
    /* API 1.7. Has the core call fn just before disk mode unmounts the data volume, when a computer has taken the
     * player over USB: 3.1.1 waits while any file on the volume is open, and the computer gets the disk only after.
     * fn closes every file the extension holds open; the computer may change them, so open them again afterwards.
     * It runs in the interface task, the one menus, lists and most of Apple's file access run in, and the core calls
     * each in load order. Call it from rainbos_init. Returns 0, or -1 when fn is 0 or the core's table of 16 is
     * full. */
    int (*on_unmount)(void (*fn)(void));
    /* API 1.8. Adds an option to Options at `order`, one of the RAINBOS_OPTION_ numbers; options with the same number
     * show in the order they were added. Holding Select on a row of a music list opens Options, titled Options, with
     * the options that apply to the row and the first highlighted, whether or not anything plays; when none applies,
     * Apple adds the row to On-The-Go as stock does. Call it from rainbos_init. Returns 0, or -1 when option is 0 or
     * the core's table of 8 is full. */
    int (*add_option)(unsigned order, const struct rainbos_option *option);
};

/* The core calls this once, after loading the extension and before installing its hooks. */
void rainbos_init(const struct rainbos_api *api);

/* A hook handler runs before the instruction its site held. It gets the registers at the site, r[0] to r[12] and
 * lr at r[13]; what it writes there takes effect when it returns. The stack pointer at the site is RAINBOS_SP(r). */
typedef void (*rainbos_hook)(rainbos_u32 *r);
#define RAINBOS_SP(r) ((rainbos_u32)&(r)[14])

/* What an extension written for the 4G mono finds here in its place (ticket 0243). The core builds with
 * RAINBOS_CORE and sees none of it. */
#ifndef RAINBOS_CORE

/* External power: GPIO L3 is low on FireWire or charger power and L4 high on USB power. The 4G mono reads GPIO C2
 * and D3 instead; an extension that writes files only on battery tests this when it is defined. */
#define RAINBOS_EXTERNAL_POWER() \
    (!(*(volatile rainbos_u32 *)0x6000d13c & 0x08) || (*(volatile rainbos_u32 *)0x6000d13c & 0x10))

/* Files. 3.1.1's calls are apple_current_volume(), apple_open(volume, path, mode) -> a descriptor or a negative
 * error, and read, write and close on the descriptor. 1.3's open takes the volume's number and a block size and
 * returns a file object, which read, write and close take as 3.1.1's take a descriptor; opening to write keeps a
 * file's old bytes past what is written. So an extension's apple_current_volume and apple_open become these, which
 * give 3.1.1's behaviour: volume 0, the data volume, and a file opened to write starts empty. Code written for
 * 1.3's own calls defines RAINBOS_APPLE_FILES before it includes this header and binds apple_open as apple.ld
 * gives it. */
#ifndef RAINBOS_APPLE_FILES
#define apple_current_volume rainbos_current_volume
#define apple_open rainbos_open
extern int apple_file_open(int volume, const char *path, int mode, unsigned block_bytes);
extern int apple_remove(const char *path, int volume);

static inline void *rainbos_current_volume(void)
{
    return 0;
}

static inline int rainbos_open(void *volume, const char *path, int mode)
{
    int file;
    if (mode & 2)
        apple_remove(path, (int)volume);
    file = apple_file_open((int)volume, path, mode, 0x400);
    return file ? file : -1;
}
#endif

#endif

#endif
