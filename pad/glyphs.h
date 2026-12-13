/* The game's own button icons, drawn on top of the frame.
 *
 * The four controller atlases are read from the player's GAME.DAT while the game runs (nothing from the
 * game is stored in the mod) and unpacked with the Oodle library the game has loaded. They are drawn as
 * textured squares after the hook has drawn its text.
 */
#ifndef GLYPHS_H
#define GLYPHS_H
#include <stdint.h>

enum { FAMILY_XBOX, FAMILY_PS4, FAMILY_PS5, FAMILY_SWITCH, FAMILIES };
/* Sheets to draw from: the controller families, the game's keyboard atlas, and our letters for its keys. */
enum { SHEET_KEYS = FAMILIES, SHEET_LETTERS, SHEETS };
/* Letters for the blank key, in the order of the letter sheet. */
enum { LETTER_F, LETTER_NUM5, LETTER_NUM8, LETTER_NUM2, LETTER_NUM0, LETTERS };

/* Cells of the 8 x 8 atlases; the same place holds the same physical button in all four. */
#define GLYPH_LEFT 1, 0   /* XInput X */
#define GLYPH_BOTTOM 2, 0 /* XInput A */
#define GLYPH_RIGHT 3, 0  /* XInput B */
#define GLYPH_TOP 4, 0    /* XInput Y */
#define GLYPH_DPAD_UD 1, 6

/* Swap the hook's "next Present" pointer for ours. Call every pass; returns 1 once icons can be drawn. */
int glyphs_ready(uint8_t *hook, void (*log)(const char *, unsigned));
void glyphs_clear(void);
/* Screen position and size are in pixels of a 1920 x 1080 screen. */
void glyphs_add(int column, int row, int x, int y, int size);
/* The keyboard atlas's blank key with a letter on it, and its ready-made Enter and Backspace keys. */
void glyphs_add_key(int letter, int x, int y, int size);
void glyphs_add_enter(int x, int y, int size);
void glyphs_add_backspace(int x, int y, int height);
int glyphs_have_keys(void);
void glyphs_publish(int family);
/* The game's splash art over the whole frame (black if it cannot be read): 0 none, 255 opaque. */
void glyphs_curtain(int level);
#endif
