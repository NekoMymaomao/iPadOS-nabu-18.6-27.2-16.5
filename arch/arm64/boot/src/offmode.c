#include "../../../../drivers/board/battery_core.h"

static int offmode_shown_tenths = -1;

static int
offmode_percent(void)
{
	const int flags = (int)charger_shared.flags;
	if (!(flags & LOADER_BATTERY_VALID)) {
		return offmode_shown_tenths < 0 ? charger_shared.soc_percent : (offmode_shown_tenths + 5) / 10;
	}
	const int mv = (flags & LOADER_BATTERY_VOLTAGE_VALID) ? charger_shared.voltage_mv : -1;
	const int gaining = (flags & LOADER_BATTERY_CHARGER_PRESENT) && charger_shared.current_ma < BAT_GAINING_MA;
	offmode_shown_tenths = bat_shown_tenths(offmode_shown_tenths,
	    bat_estimate_tenths(charger_shared.soc_percent, (flags & LOADER_BATTERY_SOC_ESTIMATED) != 0, mv, charger_shared.current_ma),
	    gaining);
	return (offmode_shown_tenths + 5) / 10;
}

typedef struct {
	uint16_t scan_code;
	char16 unicode;
} efi_input_key;

typedef struct efi_simple_input {
	efi_status (EFIAPI *reset)(struct efi_simple_input *self, uint8_t extended);
	efi_status (EFIAPI *read_key_stroke)(struct efi_simple_input *self, efi_input_key *key);
	void *wait_for_key;
} efi_simple_input;

#define OFFMODE_SCAN_UP     0x01
#define OFFMODE_CAPACITY_MAH 8720u
#define OFFMODE_AWAKE_S     5
#define OFFMODE_UNPLUGGED_S 3
#define EFI_RESET_SHUTDOWN  2

static const uint8_t offmode_font[47][7] = {
	{ 0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e },
	{ 0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e },
	{ 0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f },
	{ 0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e },
	{ 0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02 },
	{ 0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e },
	{ 0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e },
	{ 0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
	{ 0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e },
	{ 0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c },
	{ 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 },
	{ 0x0e, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0e },
	{ 0x0e, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0e },
	{ 0x00, 0x04, 0x15, 0x0e, 0x15, 0x04, 0x00 },
	{ 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00 },
	{ 0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 },
	{ 0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e },
	{ 0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e },
	{ 0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e },
	{ 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f },
	{ 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10 },
	{ 0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f },
	{ 0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 },
	{ 0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e },
	{ 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c },
	{ 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },
	{ 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f },
	{ 0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11 },
	{ 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 },
	{ 0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },
	{ 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10 },
	{ 0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d },
	{ 0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11 },
	{ 0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e },
	{ 0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e },
	{ 0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04 },
	{ 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a },
	{ 0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11 },
	{ 0x11, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04 },
	{ 0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f },
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
	{ 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 },
	{ 0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00 },
	{ 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 },
	{ 0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 },
	{ 0x00, 0x00, 0x00, 0x00, 0x0c, 0x04, 0x08 },
};

#define OFFMODE_GLYPH_OPEN  11
#define OFFMODE_GLYPH_CLOSE 12
#define OFFMODE_GLYPH_STAR  13
#define OFFMODE_GLYPH_DASH  14
#define OFFMODE_SPEED_CELLS 5

static uint32_t offmode_speed_x, offmode_speed_y, offmode_speed_scale;

static void
offmode_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
	if (x >= SCREEN.width || y >= SCREEN.height) return;
	if (w > SCREEN.width - x) w = SCREEN.width - x;
	if (h > SCREEN.height - y) h = SCREEN.height - y;
	for (uint32_t row = y; row < y + h; row++) {
		uint32_t *line = (uint32_t *)(uintptr_t)(SCREEN.base + (uint64_t)row * SCREEN.stride);
		for (uint32_t col = x; col < x + w; col++) line[col] = color;
	}
}

static void
offmode_glyph(unsigned glyph, uint32_t x, uint32_t y, uint32_t scale, uint32_t color)
{
	for (unsigned row = 0; row < 7; row++)
		for (unsigned col = 0; col < 5; col++)
			if (offmode_font[glyph][row] & (0x10 >> col))
				offmode_rect(x + col * scale, y + row * scale, scale, scale, color);
}

static unsigned
offmode_glyph_of(char c)
{
	if (c >= '0' && c <= '9') return (unsigned)(c - '0');
	if (c >= 'A' && c <= 'Z') return 15u + (unsigned)(c - 'A');
	switch (c) {
	case '%': return 10;
	case '[': return 11;
	case ']': return 12;
	case '*': return 13;
	case '-': return 14;
	case '>': return 42;
	case '+': return 43;
	case '/': return 44;
	case '?': return 45;
	case ',': return 46;
	default: return 41;
	}
}

static const struct { uint32_t code; uint32_t rows[24]; } offmode_cjk[] = {
	{ 0x91cd, { 0x000000u, 0x000000u, 0x000000u, 0x00fff0u, 0x1fff00u, 0x001800u, 0x001800u, 0x7ffffeu, 0x001800u, 0x001800u, 0x0ffff0u, 0x0c1830u, 0x0c1830u, 0x0ffff0u, 0x0c1830u, 0x0c1830u, 0x0ffff0u, 0x001800u, 0x001800u, 0x1ffff8u, 0x001800u, 0x001800u, 0x3ffffcu, 0x7ffffeu } },
	{ 0x7f6e, { 0x000000u, 0x000000u, 0x000000u, 0x1ffff8u, 0x1ffffcu, 0x18c30cu, 0x18c31cu, 0x1ffffcu, 0x001800u, 0x3ffffcu, 0x3ffffcu, 0x003000u, 0x07ffe0u, 0x0fffe0u, 0x040020u, 0x07ffe0u, 0x040020u, 0x07ffe0u, 0x07ffe0u, 0x040020u, 0x0fffe0u, 0x040020u, 0x3ffffcu, 0x7ffffeu } },
	{ 0x6570, { 0x000000u, 0x000000u, 0x030000u, 0x333180u, 0x133100u, 0x1b6100u, 0x1b4300u, 0x7ffbfeu, 0x0783feu, 0x07c718u, 0x1f7718u, 0x3b3718u, 0x730d10u, 0x020db0u, 0x0601b0u, 0x3ff0f0u, 0x3ff0e0u, 0x0860e0u, 0x1860e0u, 0x1fc0f0u, 0x0381b0u, 0x07e318u, 0x1e4e0eu, 0x781c06u } },
	{ 0x636e, { 0x000000u, 0x000000u, 0x080000u, 0x0c3ffcu, 0x0c7ffcu, 0x0c600cu, 0x0c600cu, 0x7f600cu, 0x7f7ffcu, 0x0c7ffcu, 0x0c60c0u, 0x0c60c0u, 0x0c7ffeu, 0x0d7ffeu, 0x1f60c0u, 0x7c60c0u, 0x6c60c0u, 0x0c6ffcu, 0x0c6ffcu, 0x0c4804u, 0x0cc804u, 0x0cc804u, 0x0d8ffcu, 0x3d8ffcu } },
	{ 0x5145, { 0x000000u, 0x000000u, 0x001000u, 0x001800u, 0x001c00u, 0x000c00u, 0x3ffffcu, 0x3ffffeu, 0x00c000u, 0x01c180u, 0x0381c0u, 0x0700e0u, 0x0e0070u, 0x1ffff8u, 0x1fff1cu, 0x00c308u, 0x00c300u, 0x00c300u, 0x018300u, 0x018306u, 0x038306u, 0x070306u, 0x1e03feu, 0x3803fcu } },
	{ 0x7535, { 0x000000u, 0x000000u, 0x001000u, 0x001800u, 0x001800u, 0x001800u, 0x1ffff8u, 0x1ffff8u, 0x181818u, 0x181818u, 0x181818u, 0x1ffff8u, 0x1ffff8u, 0x181818u, 0x181818u, 0x181818u, 0x1ffff8u, 0x1ffff8u, 0x181800u, 0x181806u, 0x001806u, 0x001806u, 0x001ffeu, 0x000ffcu } },
	{ 0x5feb, { 0x000000u, 0x000000u, 0x0c0300u, 0x0c0300u, 0x0c0300u, 0x0c0300u, 0x0e7ff8u, 0x2f7ff8u, 0x2d0318u, 0x2d8318u, 0x6d8318u, 0x6c0318u, 0x6c0318u, 0x4cfffeu, 0x0cfffeu, 0x0c0780u, 0x0c0780u, 0x0c0680u, 0x0c0cc0u, 0x0c0ce0u, 0x0c1870u, 0x0c3038u, 0x0cf01cu, 0x0dc00eu } },
	{ 0x901f, { 0x000000u, 0x000000u, 0x000200u, 0x000300u, 0x300300u, 0x18fffeu, 0x0cfffcu, 0x060300u, 0x007ff8u, 0x007ffcu, 0x00430cu, 0x7c430cu, 0x7c430cu, 0x04fffcu, 0x047fd8u, 0x0407c0u, 0x041f60u, 0x043b38u, 0x04731cu, 0x04e30cu, 0x0e8300u, 0x1f0000u, 0x71fdfeu, 0x607ffeu } },
	{ 0x542f, { 0x000000u, 0x000000u, 0x001000u, 0x001800u, 0x001800u, 0x000c00u, 0x0ffff8u, 0x0ffff8u, 0x0c0018u, 0x0c0018u, 0x0c0018u, 0x0ffff8u, 0x0ffff0u, 0x080000u, 0x080000u, 0x19fff8u, 0x19fff8u, 0x190018u, 0x190018u, 0x190018u, 0x310018u, 0x31fff8u, 0x71fff8u, 0x610018u } },
	{ 0x52a8, { 0x000000u, 0x000000u, 0x000000u, 0x000080u, 0x3fe080u, 0x3fe080u, 0x000080u, 0x000080u, 0x000ffeu, 0x000ffeu, 0x7ff186u, 0x7ff186u, 0x0c0186u, 0x0c0186u, 0x0c4184u, 0x086184u, 0x186104u, 0x18230cu, 0x11f30cu, 0x3ff30cu, 0x3c360cu, 0x000e0cu, 0x000c9cu, 0x0018f8u } },
	{ 0x5173, { 0x000000u, 0x000000u, 0x000000u, 0x030060u, 0x0300c0u, 0x0180c0u, 0x018180u, 0x0ffff8u, 0x1ffff8u, 0x001800u, 0x001800u, 0x001800u, 0x001800u, 0x001800u, 0x3ffffeu, 0x3ffffcu, 0x003c00u, 0x003600u, 0x007700u, 0x00e380u, 0x01c1c0u, 0x0780f0u, 0x3e007cu, 0x38001eu } },
	{ 0x673a, { 0x000000u, 0x000000u, 0x060000u, 0x060000u, 0x060ff0u, 0x060db0u, 0x060c30u, 0x3fcc30u, 0x7fec30u, 0x060c30u, 0x060c30u, 0x0e0c30u, 0x0f0c30u, 0x1f8c30u, 0x1ecc30u, 0x16cc30u, 0x364830u, 0x661830u, 0x661830u, 0x461833u, 0x063033u, 0x063033u, 0x066032u, 0x06603eu } },
	{ 0x5b89, { 0x000000u, 0x000000u, 0x001000u, 0x003000u, 0x001800u, 0x3ffffcu, 0x3ffffcu, 0x30000cu, 0x30300cu, 0x30700cu, 0x006000u, 0x00e000u, 0x3ffffeu, 0x3ffffcu, 0x018180u, 0x030180u, 0x070300u, 0x07c700u, 0x00fe00u, 0x003e00u, 0x003fc0u, 0x01e1f0u, 0x0fc078u, 0x3e001cu } },
	{ 0x5353, { 0x000000u, 0x000000u, 0x001000u, 0x001800u, 0x001ffcu, 0x001ffcu, 0x001800u, 0x001800u, 0x0ffff0u, 0x0c0030u, 0x0c0010u, 0x0d00b0u, 0x0ffff0u, 0x0c0030u, 0x0c0010u, 0x0ffff0u, 0x0ffff0u, 0x001800u, 0x001800u, 0x7ffffeu, 0x3ffffeu, 0x001800u, 0x001800u, 0x001800u } },
	{ 0x97f3, { 0x000000u, 0x000000u, 0x001000u, 0x001800u, 0x001c00u, 0x1ffffcu, 0x0300c0u, 0x0300c0u, 0x0181c0u, 0x018180u, 0x7ffffeu, 0x7ffffeu, 0x000000u, 0x000000u, 0x07fff0u, 0x07fff0u, 0x040030u, 0x040030u, 0x07fff0u, 0x07fff0u, 0x040030u, 0x040030u, 0x07fff0u, 0x07fff0u } },
	{ 0x91cf, { 0x000000u, 0x000000u, 0x000000u, 0x0ffff0u, 0x0c0030u, 0x0ffff0u, 0x0ffff0u, 0x0c0030u, 0x0ffff0u, 0x000000u, 0x7ffffeu, 0x000000u, 0x07e7e0u, 0x0ffff8u, 0x0c1810u, 0x0ffff0u, 0x0c1810u, 0x0ffff8u, 0x0ffff0u, 0x001800u, 0x1ffff8u, 0x001800u, 0x001800u, 0x7ffffeu } },
	{ 0x952e, { 0x000000u, 0x000000u, 0x080040u, 0x180040u, 0x18fbfcu, 0x1f7bfcu, 0x3f184cu, 0x6013feu, 0x6037feu, 0x7f204cu, 0x3f604cu, 0x0cfbfcu, 0x0c78c0u, 0x0c0840u, 0x7f1bfcu, 0x7fdbfcu, 0x0c7840u, 0x0c73fcu, 0x0c37feu, 0x0c3040u, 0x0f3840u, 0x0e6c40u, 0x1cc780u, 0x1983feu } },
	{ 0x79fb, { 0x000000u, 0x000000u, 0x000100u, 0x078380u, 0x3f0300u, 0x3e0ff8u, 0x041c18u, 0x063830u, 0x042660u, 0x7f83c0u, 0x7f8380u, 0x0e0f40u, 0x0e7cc0u, 0x1f21fcu, 0x1f83feu, 0x14860cu, 0x341c0cu, 0x243a18u, 0x6423b8u, 0x4401f0u, 0x0400e0u, 0x040380u, 0x041f00u, 0x067c00u } },
	{ 0x6e90, { 0x000000u, 0x000000u, 0x000000u, 0x387ffcu, 0x1cfffeu, 0x06c080u, 0x00c180u, 0x00c180u, 0x00dffcu, 0x20d80cu, 0x70d80cu, 0x1cdffcu, 0x08dffcu, 0x00d80cu, 0x00d80cu, 0x00dffcu, 0x0481c0u, 0x0c8080u, 0x0d8c98u, 0x19988cu, 0x19b88cu, 0x333086u, 0x332186u, 0x260780u } },
	{ 0x786e, { 0x000000u, 0x000000u, 0x000400u, 0x000600u, 0x7fcff0u, 0x0c0ff0u, 0x0c1860u, 0x083060u, 0x183ffcu, 0x187ffcu, 0x18718cu, 0x1f9184u, 0x3f918cu, 0x319ffcu, 0x79998cu, 0x799184u, 0x19918cu, 0x19bffcu, 0x19bffcu, 0x19b184u, 0x1fb18cu, 0x1f618cu, 0x18618cu, 0x10c1bcu } },
	{ 0x8ba4, { 0x000000u, 0x000000u, 0x000180u, 0x080180u, 0x0e0180u, 0x070180u, 0x030180u, 0x000180u, 0x000180u, 0x000180u, 0x7e0180u, 0x7e0180u, 0x060380u, 0x060380u, 0x0603c0u, 0x0603c0u, 0x0602c0u, 0x060660u, 0x064660u, 0x06cc30u, 0x078c30u, 0x071818u, 0x0c380cu, 0x00700eu } },
};

static const uint32_t *
offmode_cjk_glyph(uint32_t code)
{
	for (unsigned i = 0; i < sizeof(offmode_cjk) / sizeof(offmode_cjk[0]); i++)
		if (offmode_cjk[i].code == code) return offmode_cjk[i].rows;
	return NULL;
}

static void
offmode_cjk_glyph_draw(const uint32_t *rows, uint32_t x, uint32_t y, uint32_t scale, uint32_t color)
{
	for (unsigned row = 0; row < 24; row++)
		for (unsigned col = 0; col < 24; col++)
			if (rows[row] & (0x800000u >> col))
				offmode_rect(x + col * scale, y + row * scale, scale, scale, color);
}

/* Returns the byte length of the next UTF-8 sequence and its code point, or 0 on invalid input. */
static int
offmode_utf8_next(const char *s, uint32_t *code)
{
	uint8_t c = (uint8_t)s[0];
	if (c < 0x80) { *code = c; return 1; }
	int n = (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
	if (!n) return 0;
	uint32_t cp = c & (0x7fu >> n);
	for (int i = 1; i < n; i++) {
		uint8_t d = (uint8_t)s[i];
		if ((d & 0xc0) != 0x80) return 0;
		cp = (cp << 6) | (d & 0x3fu);
	}
	*code = cp;
	return n;
}

static void
offmode_text(const char *text, uint32_t x, uint32_t y, uint32_t scale, uint32_t color)
{
	for (; *text != 0; ) {
		uint32_t cp = 0;
		int n = offmode_utf8_next(text, &cp);
		if (n > 1) {
			const uint32_t *rows = offmode_cjk_glyph(cp);
			if (rows) {
				offmode_cjk_glyph_draw(rows, x, y, scale, color);
				x += 25 * scale;
				text += n;
				continue;
			}
		}
		offmode_glyph(offmode_glyph_of(*text), x, y, scale, color);
		x += 6 * scale;
		text += n ? n : 1;
	}
}

static uint32_t
offmode_text_width(const char *text, uint32_t scale)
{
	uint32_t w = 0;
	for (; *text != 0; ) {
		uint32_t cp = 0;
		int n = offmode_utf8_next(text, &cp);
		if (n > 1 && offmode_cjk_glyph(cp)) w += 25 * scale;
		else w += 6 * scale;
		text += n ? n : 1;
	}
	return w;
}

static void
offmode_draw(int percent, int charging)
{
	const uint32_t green = 0x0034c759, white = 0x00ffffff, grey = 0x00505050;
	uint32_t cx = SCREEN.width / 2, cy = SCREEN.height / 2;
	uint32_t bw = SCREEN.width / 6, bh = bw / 2, bx = cx - bw / 2, by = cy - bh;
	uint32_t edge = bw / 40 ? bw / 40 : 1;
	unsigned digits[4], count = 0;
	int shown = percent < 0 ? 0 : percent > 100 ? 100 : percent;

	memset((void *)(uintptr_t)SCREEN.base, 0, (size_t)SCREEN.stride * SCREEN.height);
	offmode_rect(bx, by, bw, edge, white);
	offmode_rect(bx, by + bh - edge, bw, edge, white);
	offmode_rect(bx, by, edge, bh, white);
	offmode_rect(bx + bw - edge, by, edge, bh, white);
	offmode_rect(bx + bw, by + bh / 3, edge * 2, bh / 3, white);
	uint32_t inner = bw - 4 * edge;
	offmode_rect(bx + 2 * edge, by + 2 * edge, inner * (uint32_t)shown / 100, bh - 4 * edge, charging ? green : grey);

	do {
		digits[count++] = (unsigned)(shown % 10);
		shown /= 10;
	} while (shown && count < 3);
	uint32_t scale = SCREEN.width / 200 ? SCREEN.width / 200 : 1;
	uint32_t advance = 6 * scale, width = advance * (count + 1);
	uint32_t x = cx - width / 2, y = by + bh + 8 * scale;
	while (count) {
		offmode_glyph(digits[--count], x, y, scale, white);
		x += advance;
	}
	offmode_glyph(10, x, y, scale, white);
	offmode_speed_scale = scale;
	offmode_speed_x = cx - 6 * scale * (OFFMODE_SPEED_CELLS + 2) / 2;
	offmode_speed_y = y + 12 * scale;
}

static const char *
offmode_charger_name(uint32_t apsd)
{
	if (apsd == 0) return "UNKNOWN";
	if (apsd & SMB5_APSD_QC3) return "QC3";
	if (apsd & SMB5_APSD_QC2) return "QC2";
	if (apsd & SMB5_APSD_DCP) return "DCP";
	if (apsd & SMB5_APSD_CDP) return "CDP";
	if (apsd & SMB5_APSD_OCP) return "OCP";
	if (apsd & SMB5_APSD_FLOAT) return "FLOAT";
	if (apsd & SMB5_APSD_SDP) return "PC";
	return "OTHER";
}

static char *
offmode_put_num(char *o, uint32_t v)
{
	char d[10];
	int n = 0;

	do {
		d[n++] = (char)('0' + v % 10);
		v /= 10;
	} while (v && n < 10);
	while (n) *o++ = d[--n];
	return o;
}

static void
offmode_info(void)
{
	char line[96], *o = line;
	const char *name = offmode_charger_name(smb5_shown_apsd);
	int32_t cur = charger_shared.current_ma;
	uint32_t s = offmode_speed_scale / 2;

	if (s == 0) return;
	while (*name) *o++ = *name++;
	*o++ = ' ';
	o = offmode_put_num(o, (smb5_shown_qc & 0x04u) ? 12 : (smb5_shown_qc & 0x02u) ? 9 : 5);
	*o++ = 'V';
	*o++ = ' '; *o++ = ' '; *o++ = 'I'; *o++ = 'N'; *o++ = ' ';
	o = offmode_put_num(o, smb5_shown_aicl);
	*o++ = '/';
	o = offmode_put_num(o, smb5_shown_icl);
	*o++ = ' '; *o++ = ' '; *o++ = 'B'; *o++ = 'A'; *o++ = 'T'; *o++ = ' ';
	if (cur < 0) {
		*o++ = '-';
		cur = -cur;
	}
	o = offmode_put_num(o, (uint32_t)cur);
	*o++ = '/';
	o = offmode_put_num(o, smb5_shown_fcc);
	*o = 0;
	uint32_t w = (uint32_t)(o - line) * 6 * s, y = offmode_speed_y + 24 * s;
	offmode_rect(0, y, SCREEN.width, 7 * s, 0);
	offmode_text(line, SCREEN.width / 2 - w / 2, y, s, 0x00808080);

	int soc = offmode_shown_tenths < 0 ? 0 : offmode_shown_tenths > 1000 ? 100 : offmode_shown_tenths / 10;
	o = line;
	o = offmode_put_num(o, OFFMODE_CAPACITY_MAH * (uint32_t)soc / 100);
	*o++ = '/';
	o = offmode_put_num(o, OFFMODE_CAPACITY_MAH);
	*o++ = ' '; *o++ = 'M'; *o++ = 'A'; *o++ = 'H';
	*o = 0;
	w = (uint32_t)(o - line) * 6 * s;
	y += 12 * s;
	offmode_rect(0, y, SCREEN.width, 7 * s, 0);
	offmode_text(line, SCREEN.width / 2 - w / 2, y, s, 0x00ffffff);
}

static void
offmode_speed(int pos, int fast)
{
	const uint32_t green = 0x0034c759, white = 0x00ffffff, amber = 0x00ffcc00;
	uint32_t s = offmode_speed_scale, x = offmode_speed_x, advance = 6 * s;

	if (s == 0) return;
	offmode_rect(x, offmode_speed_y, advance * (OFFMODE_SPEED_CELLS + 2), 7 * s, 0);
	if (pos < 0) return;
	offmode_glyph(OFFMODE_GLYPH_OPEN, x, offmode_speed_y, s, white);
	for (int i = 0; i < OFFMODE_SPEED_CELLS; i++) {
		x += advance;
		offmode_glyph(i == pos ? OFFMODE_GLYPH_STAR : OFFMODE_GLYPH_DASH, x, offmode_speed_y, s,
		    i == pos ? (fast ? green : amber) : white);
	}
	offmode_glyph(OFFMODE_GLYPH_CLOSE, x + advance, offmode_speed_y, s, white);
}

static void
offmode_power_off(void)
{
	print("offmode: powering off\n");
	flush_log();
	ST->rt->reset_system(EFI_RESET_SHUTDOWN, 0, 0, NULL);
}

static void
offmode_prepare_charging(void)
{
	if (!PLAT->uefi_charger) return;
	charger_start();
	smb5_charge_enable();
}

static void
offmode_charge(int with_usb)
{
	efi_simple_input *keys = ST->con_in;
	uint64_t freq = READ_SYSREG(CNTFRQ_EL0);
	uint64_t woke = READ_SYSREG(CNTVCT_EL0), last_poll = 0;
	unsigned unplugged = 0;
	int awake = 1, last_percent = -2, last_charging = -1;
	int speed_pos = 0, speed_dir = 1;
	unsigned polls = 0;
	int usb_released = 0;
	uint64_t released_at = 0;
	uint64_t entered = READ_SYSREG(CNTVCT_EL0);
	uint64_t speed_at = 0;

	screen_quiet = 1;
	print("offmode: charging with the system off; volume up starts it\n");
	flush_log();
	for (;;) {
		efi_input_key key;
		if (keys != NULL && !EFI_ERROR(keys->read_key_stroke(keys, &key))) {
			print("offmode: key scan %x char %x\n", (uint64_t)key.scan_code, (uint64_t)key.unicode);
			panel_light(1);
			if (key.scan_code == OFFMODE_SCAN_UP) {
				print("offmode: starting the system\n");
				memset((void *)(uintptr_t)SCREEN.base, 0, (size_t)SCREEN.stride * SCREEN.height);
				screen_quiet = 0;
				if (usb_released) {
					flush_log();
					ST->rt->reset_system(0, 0, 0, NULL);
				}
				return;
			}
			awake = 1;
			last_percent = -2;
			woke = READ_SYSREG(CNTVCT_EL0);
		}
		if (with_usb) usb_poll_command();
		if (with_usb && usb_released == 0 && !usb_connected && USB != NULL && READ_SYSREG(CNTVCT_EL0) - entered >= 3 * freq) {
			efi_status st = USB->stop();
			print("offmode: no USB host, releasing USB for charger detection: %x\n", (uint64_t)st);
			with_usb = 0;
			usb_released = 1;
			released_at = READ_SYSREG(CNTVCT_EL0);
		}
		int pc_port = (smb5_shown_apsd & 0x100u) && (smb5_shown_apsd & (SMB5_APSD_SDP | SMB5_APSD_CDP));
		int untyped = !(smb5_shown_apsd & 0x100u) && READ_SYSREG(CNTVCT_EL0) - released_at >= 10 * freq;
		if (usb_released == 1 && USB != NULL && (pc_port || untyped)) {
			efi_status st = USB->start_ex(&usb_set);
			print("offmode: %s, USB back for fastboot: %x\n",
			    pc_port ? "the charger is a computer's port" : "no charger type 10 s after release", (uint64_t)st);
			with_usb = !EFI_ERROR(st);
			usb_connected = 0;
			usb_rx_queued = 0;
			usb_released = 2;
		}
		uint64_t now = READ_SYSREG(CNTVCT_EL0);
		if (now - last_poll >= freq) {
			uint8_t present = 1;
			last_poll = now;
			if (wdt_armed) wdt_pet();
			charger_poll();
			smb5_charge_enable();
			smb5_apsd_kick(with_usb);
			if (++polls % 10 == 1) smb5_report();
			if (charger_shared.temperature_c > 0 && charger_shared.temperature_c < 60) {
				smb5_fastcharge(charger_shared.temperature_c);
			}
			if (CHARGER_EX != NULL && !EFI_ERROR(CHARGER_EX->get_charger_presence(&present)) && !present) {
				if (++unplugged >= OFFMODE_UNPLUGGED_S) {
					panel_light(1);
					print("offmode: charger removed, powering off\n");
					flush_log();
					ST->rt->reset_system(EFI_RESET_SHUTDOWN, 0, 0, NULL);
				}
			} else {
				unplugged = 0;
			}
			int charging = (charger_shared.flags & LOADER_BATTERY_CHARGING) != 0;
			int percent = offmode_percent();
			if (awake && (percent != last_percent || charging != last_charging)) {
				offmode_draw(percent, charging);
				speed_at = 0;
				last_percent = percent;
				last_charging = charging;
			}
			if (awake) offmode_info();
		}
		if (awake && last_percent != -2) {
			int charging = (charger_shared.flags & LOADER_BATTERY_CHARGING) != 0;
			uint64_t step = smb5_fast ? freq / 8 : freq / 2;
			if (!charging) {
				if (speed_at != 0) offmode_speed(-1, 0);
				speed_at = 0;
			} else if (now - speed_at >= step) {
				speed_at = now;
				offmode_speed(speed_pos, smb5_fast);
				if (speed_pos + speed_dir < 0 || speed_pos + speed_dir >= OFFMODE_SPEED_CELLS) speed_dir = -speed_dir;
				speed_pos += speed_dir;
			}
		}
		if (awake && now - woke >= OFFMODE_AWAKE_S * freq) {
			awake = 0;
			panel_light(0);
		}
		BS->stall(50000);
	}
}
