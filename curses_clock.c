
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <ncurses.h>
#include <time.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <math.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <glib-object.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <json-glib/json-glib.h>

//
// global variables
//
int rows, columns; // window size

// FONTDIR is where `make install` puts the bundled fonts (see the Makefile).
// When it's compiled in, it joins the default fontpath right after ./fonts, so
// a checkout still prefers its own fonts and an installed binary finds its own.
#ifdef FONTDIR
#define FONTDIR_ENTRY "\t\t\"" FONTDIR "\","
#else
#define FONTDIR_ENTRY ""
#endif

static const gchar *default_config = "\
{\
	\"timezones\": [\
		\"\",\
                \"America/New_York\",\
                \"GMT\",\
                \"Europe/Paris\",\
                \"Asia/Baghdad\",\
                \"Asia/Singapore\",\
                \"Asia/Tokyo\"\
	],\
	\"font\": \"spleen-12x24.psfu\",\
	\"fontpath\": [\
		\".\",\
		\"./fonts\",\
" FONTDIR_ENTRY "\
		\"~/.local/share/consolefonts\",\
		\"/usr/share/consolefonts\",\
		\"/usr/lib/kbd/consolefonts\"\
	]\
}\
";

// PSF v2 header, as it sits at the start of the file
struct Header {
	guint32 magic;
	guint32 version;
	guint32 header_size;
	guint32 flags;
	guint32 glyphs;
	guint32 char_size;
	guint32 height;
	guint32 width;
};

struct Font {
	int glyphs, height, width, char_size, bytes_per_row, font_start;
	unsigned char *data;  // the whole (uncompressed) font, sized to fit
	gsize size;           // bytes in data
	struct Header header; // copied from the start of data for PSF v2 fonts
	unsigned int charmap[512];
	GHashTable *unicode_map; // code point -> glyph index, NULL if the font has no unicode table
};

struct Font myfont;

#define MAX_TIMEZONES 20
GTimeZone *zones[MAX_TIMEZONES + 1]; // NULL-terminated, built once at startup

/********************************
 *        functions
 */

static FILE *logfile = NULL; // open only when CCLOCK_DEBUG is set

// Every GLib message below error/critical lands here. Without CCLOCK_DEBUG
// they're dropped: stderr is the curses screen, so printing them would just
// scribble over the clock.
void LogToFile(const gchar *log_domain, GLogLevelFlags log_level,
               const gchar *message, gpointer user_data) {
	if (logfile == NULL) {
		return;
	}

	fprintf(logfile, "%s\n", message);
}

// Open $XDG_STATE_HOME/curses-clock/curses_clock.log if CCLOCK_DEBUG is set
// to anything but "" or "0". Returns quietly with logging off otherwise.
void open_debug_log() {
	const gchar *debug = g_getenv("CCLOCK_DEBUG");
	if (debug == NULL || debug[0] == '\0' || g_strcmp0(debug, "0") == 0) {
		return;
	}

#if GLIB_CHECK_VERSION(2, 72, 0)
	gchar *dir = g_build_filename(g_get_user_state_dir(), "curses-clock", NULL);
#else
	const gchar *state_home = g_getenv("XDG_STATE_HOME");
	gchar *dir = (state_home != NULL && state_home[0] != '\0')
	                 ? g_build_filename(state_home, "curses-clock", NULL)
	                 : g_build_filename(g_get_home_dir(), ".local", "state", "curses-clock", NULL);
#endif
	gchar *path = g_build_filename(dir, "curses_clock.log", NULL);

	if (g_mkdir_with_parents(dir, 0700) != 0 || (logfile = g_fopen(path, "a")) == NULL) {
		fprintf(stderr, "CCLOCK_DEBUG: unable to open %s, logging disabled\n", path);
	} else {
		setvbuf(logfile, NULL, _IOLBF, 0); // line buffered, so a crash doesn't eat the tail
		printf("debug log: %s\n", path);
	}

	g_free(path);
	g_free(dir);
}

// glyph index for a code point: from the font's unicode table when it has
// one, otherwise assume glyph index == code point (true for many Latin fonts)
unsigned int glyph_for(gunichar cp) {
	gpointer glyph;

	if (myfont.unicode_map != NULL &&
	    g_hash_table_lookup_extended(myfont.unicode_map, GUINT_TO_POINTER(cp), NULL, &glyph) &&
	    GPOINTER_TO_UINT(glyph) < G_N_ELEMENTS(myfont.charmap)) {
		return GPOINTER_TO_UINT(glyph);
	}

	if (cp < (gunichar)myfont.glyphs && cp < G_N_ELEMENTS(myfont.charmap)) {
		return cp;
	}

	return 0;
}

// one row of a glyph, left-aligned in bytes_per_row * 8 bits, with the
// padding bits past the font's width masked off
guint16 get_segment(unsigned char c, int line) {
	unsigned int row = myfont.charmap[glyph_for(c)] + line * myfont.bytes_per_row;
	guint16 segment;

	if (myfont.bytes_per_row == 1) {
		segment = myfont.data[row];
	} else if (myfont.bytes_per_row == 2) {
		segment = (myfont.data[row] << 8) | myfont.data[row + 1];
	} else {
		printf("ERROR: font has a weird bytes_per_row=%i (not 1 or 2), exiting.\n", myfont.bytes_per_row);
		exit(8);
	}

	int padding = myfont.bytes_per_row * 8 - myfont.width;
	if (padding > 0) {
		segment &= ~((1u << padding) - 1);
	}

	return segment;
}

// mask for the leftmost pixel in a glyph row: 128 for 1-byte rows, 32768 for 2-byte rows
int top_bit_mask() {
	return 1 << (myfont.bytes_per_row * 8 - 1);
}

void digits_test() {
	char *test_chars = "0129:\0";

	unsigned long chars_length = (unsigned long)g_strv_length(&test_chars);
	for (int y = 0; y <= 4; y++) {
		printf("segments for '%c' (y=%i/%lu):\n", test_chars[y], y, chars_length);

		for (int line = 0; line < myfont.height; line++) {
			guint16 raw_segment = get_segment(test_chars[y], line);

			static char b[99];
			b[0] = '\0';

			int segment = 0;

			int z = top_bit_mask(); // loop counter but contains the value for the current bit

			//			g_debug("got segment %04x for line %i on character %c, z=%i", raw_segment, line, test_chars[y], z);

			for (/* above */; z > 0; z >>= 1) {
				if ((raw_segment & z) == z) {
					int this_y = segment + y * (myfont.width + 1);
					printf("x");
					//					mvprintw(x,this_y," ",b);
				} else {
					printf(" ");
				}
				segment++;
			}

			int this_y = y * (myfont.width + 1);
			printf("\n");
			//			mvprintw(x,this_y,"%s",b);
		}
	}

	printf("END of digits_test()\n");
}

// remember the first glyph that claims a code point; later duplicates lose
void map_code_point(gunichar cp, unsigned int glyph) {
	if (!g_hash_table_contains(myfont.unicode_map, GUINT_TO_POINTER(cp))) {
		g_hash_table_insert(myfont.unicode_map, GUINT_TO_POINTER(cp), GUINT_TO_POINTER(glyph));
	}
}

// PSF v1 unicode table: for each glyph, little-endian 16-bit code points
// ending with 0xFFFF; 0xFFFE starts multi-code-point sequences, which we skip
void read_unicode_table_v1(gsize pos) {
	myfont.unicode_map = g_hash_table_new(g_direct_hash, g_direct_equal);

	for (int glyph = 0; glyph < myfont.glyphs && pos + 1 < myfont.size; glyph++) {
		gboolean in_sequence = FALSE;
		while (pos + 1 < myfont.size) {
			guint16 cp = myfont.data[pos] | (myfont.data[pos + 1] << 8);
			pos += 2;
			if (cp == 0xFFFF) {
				break;
			} else if (cp == 0xFFFE) {
				in_sequence = TRUE;
			} else if (!in_sequence) {
				map_code_point(cp, glyph);
			}
		}
	}
}

// PSF v2 unicode table: for each glyph, UTF-8 code points ending with 0xFF;
// 0xFE starts multi-code-point sequences, which we skip
void read_unicode_table_v2(gsize pos) {
	myfont.unicode_map = g_hash_table_new(g_direct_hash, g_direct_equal);

	for (int glyph = 0; glyph < myfont.glyphs && pos < myfont.size; glyph++) {
		gboolean in_sequence = FALSE;
		while (pos < myfont.size) {
			unsigned char b = myfont.data[pos];
			if (b == 0xFF) {
				pos++;
				break;
			} else if (b == 0xFE) {
				in_sequence = TRUE;
				pos++;
				continue;
			}

			gunichar cp = g_utf8_get_char_validated((const gchar *)&myfont.data[pos], myfont.size - pos);
			if (cp == (gunichar)-1 || cp == (gunichar)-2) {
				// bad UTF-8: skip a byte and keep going
				pos++;
				continue;
			}
			pos += g_unichar_to_utf8(cp, NULL);
			if (!in_sequence) {
				map_code_point(cp, glyph);
			}
		}
	}
}

int read_font(const char *filename) {
	gboolean has_unicode_table = FALSE;
	gchar *raw = NULL;
	gsize raw_len = 0;
	gsize got = 0;
	GError *error = NULL;

	if (!g_file_get_contents(filename, &raw, &raw_len, &error)) {
		printf("ERROR: unable to read font %s: %s\n", filename, error->message);
		exit(1);
	}

	if (raw_len >= 2 && ((raw[0] & 0xff) == 0x1f) && ((raw[1] & 0xff) == 0x8b)) {
		// gzip'd font: decompress in-process instead of shelling out to gzip,
		// into a memory stream that grows to whatever size the font turns out to be
		GInputStream *mem = g_memory_input_stream_new_from_data(raw, raw_len, NULL);
		GZlibDecompressor *gz = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
		GInputStream *in = g_converter_input_stream_new(mem, G_CONVERTER(gz));
		GOutputStream *out = g_memory_output_stream_new_resizable();

		if (g_output_stream_splice(out, in,
		                           G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET,
		                           NULL, &error) < 0) {
			printf("ERROR: unable to decompress font %s: %s\n", filename, error->message);
			exit(1);
		}

		got = g_memory_output_stream_get_data_size(G_MEMORY_OUTPUT_STREAM(out));
		myfont.data = g_memory_output_stream_steal_data(G_MEMORY_OUTPUT_STREAM(out));

		g_object_unref(out);
		g_object_unref(in);
		g_object_unref(gz);
		g_object_unref(mem);
		g_free(raw);
	} else {
		// uncompressed font (.psf, .psfu): the file's bytes are the font
		got = raw_len;
		myfont.data = (unsigned char *)raw;
	}

	myfont.size = got;
	printf("font %s is %i bytes uncompressed\n", filename, (int)got);

	// both PSF versions need at least their magic bytes and header to tell them apart
	if (got < 4) {
		printf("ERROR: font %s is too short (%i bytes) to be a PSF font, exiting.\n", filename, (int)got);
		exit(4);
	}
	if (got >= sizeof(myfont.header)) {
		memcpy(&myfont.header, myfont.data, sizeof(myfont.header));
	}

	// determine PSF version
	if (
	    ((myfont.data[0] & 0xff) == 0x36) && ((myfont.data[1] & 0xff) == 0x04)) {
		// v1
		myfont.width = 8;
		myfont.bytes_per_row = 1;
		myfont.font_start = 4;
		myfont.height = myfont.char_size = (myfont.data[3] & 0xff);
		gint16 mode = (myfont.data[2] & 0xff);
		if (mode & 0x01) { // PSF1_MODE512
			myfont.glyphs = 512;
		} else {
			myfont.glyphs = 256;
		}
		// PSF1_MODEHASTAB or PSF1_MODEHASSEQ: kbd treats either as "has a table"
		has_unicode_table = (mode & 0x06) != 0;
		//		printf("FONT[0-4]: x%02x x%02x x%02x x%02x\n",myfont.data[0] & 0xff, myfont.data[1] & 0xff, myfont.data[2] & 0xff, myfont.data[3] & 0xff );
		printf("FONT: width=%i height=%i bytes_per_row=%i glyphs=%i\n", myfont.width, myfont.height, myfont.bytes_per_row, myfont.glyphs);
	} else if (
	    ((myfont.data[0] & 0xff) == 0x72) && ((myfont.data[1] & 0xff) == 0xb5) && ((myfont.data[2] & 0xff) == 0x4a) && ((myfont.data[3] & 0xff) == 0x86)) {
		// v2
		if (got < sizeof(myfont.header)) {
			printf("ERROR: font %s is too short (%i bytes) for a v2 PSF header, exiting.\n", filename, (int)got);
			exit(4);
		}
		//		printf("FONT[4-7]: x%02x x%02x x%02x x%02x\n",myfont.data[4] & 0xff, myfont.data[5] & 0xff, myfont.data[6] & 0xff, myfont.data[7] & 0xff );
		//		printf("FONT[8-11]: x%02x x%02x x%02x x%02x\n",myfont.data[8] & 0xff, myfont.data[9] & 0xff, myfont.data[10] & 0xff, myfont.data[11] & 0xff );
		//		printf("FONT[8-11]: x%x (version)\n", myfont.header.version);
		//		printf("FONT[12-15]: x%x %i (header size)\n", myfont.header.header_size, myfont.header.header_size);
		//		printf("FONT[16-19]: x%x (flags)\n", myfont.header.flags);
		//		printf("FONT[20-23]: x%x (glyphs)\n", myfont.header.glyphs);
		//		printf("FONT[24-27]: x%x (char size)\n", myfont.header.char_size);
		//		printf("FONT[28-31]: x%x %i (height)\n", myfont.header.height, myfont.header.height);
		//		printf("FONT[32-35]: x%x %i (width)\n", myfont.header.width, myfont.header.width);

		// validate version and header size
		if (myfont.header.version != 0) {
			printf("ERROR: font %s is a v2 PSF which an unknown sub-version (x%x), exiting.\n",
			       filename, myfont.header.version);
			exit(5);
		}

		if (myfont.header.header_size != 32) {
			printf("ERROR: font %s is a v2 PSF which an unknown header size (x%x), exiting.\n",
			       filename, myfont.header.header_size);
			exit(6);
		}

		// bytes per row
		int bytes_per_row = (myfont.header.width + 7) / 8;
		if (myfont.header.char_size != myfont.header.height * bytes_per_row) {
			printf("ERROR: font %s is a v2 PSF which an internal inconsistency char_size=%i but we calculated it should be %i, exiting.\n",
			       filename, myfont.header.char_size, myfont.header.height * bytes_per_row);
			exit(6);
		}
		if (bytes_per_row > 2) {
			printf("ERROR: font %s is a v2 PSF with bytes_row=%i > 2, exiting.\n",
			       filename, bytes_per_row);
			exit(7);
		}
		myfont.bytes_per_row = bytes_per_row;

		myfont.glyphs = myfont.header.glyphs;
		myfont.height = myfont.header.height;
		myfont.width = myfont.header.width;
		myfont.char_size = myfont.header.char_size;
		myfont.font_start = myfont.header.header_size;
		has_unicode_table = (myfont.header.flags & 0x01) != 0; // PSF2_HAS_UNICODE_TABLE

		printf("%s is a v2 PSF\n\twith %i %ix%i characters, %i bytes each for %i total bytes of chardata.\n",
		       filename, myfont.glyphs, myfont.height, myfont.width, myfont.char_size,
		       myfont.char_size * myfont.glyphs);

	} else {
		// wtf?
		printf("FONT[0-3]: x%02x x%02x x%02x x%02x\n", myfont.data[0] & 0xff, myfont.data[1] & 0xff, myfont.data[2] & 0xff, myfont.data[3] & 0xff);
		printf("ERROR: font %s is a not a recognized PSF version, exiting.\n", filename);
		exit(4);
	}

	gsize table_start = myfont.font_start + (gsize)myfont.glyphs * myfont.char_size;
	if (table_start > myfont.size) {
		printf("ERROR: font %s is truncated: glyph data needs %lu bytes but only %lu were read, exiting.\n",
		       filename, (unsigned long)table_start, (unsigned long)myfont.size);
		exit(9);
	}
	if (has_unicode_table) {
		if (myfont.font_start == 4) {
			read_unicode_table_v1(table_start);
		} else {
			read_unicode_table_v2(table_start);
		}
		printf("FONT: unicode table maps %u code points\n", g_hash_table_size(myfont.unicode_map));
	} else {
		printf("FONT: no unicode table, assuming glyph index == ASCII code\n");
	}

	unsigned int font_pos = myfont.font_start;
	// charmap only has room for 512 glyphs, and get_segment() only looks up 256
	int mapped_glyphs = MIN(myfont.glyphs, (int)G_N_ELEMENTS(myfont.charmap));
	for (int c = 0; c < mapped_glyphs; c++) {
		// printf("c=%i <<%c>> starts at %i:\n", c, c, font_pos);
		myfont.charmap[c] = font_pos;
		font_pos += myfont.char_size;
	}

	return 0;
}

// expand a leading "~" to the user's home directory; caller frees the result
gchar *expand_home(const gchar *path) {
	if (path[0] == '~' && (path[1] == '/' || path[1] == '\0')) {
		return g_build_filename(g_get_home_dir(), path + 1, NULL);
	}
	return g_strdup(path);
}

// look for font in each directory of fontpath, returning the first match
// (or the font itself if it's already a path); NULL if nothing was found
gchar *find_font(const gchar *font, JsonArray *fontpath) {
	if (strchr(font, '/') != NULL) {
		gchar *direct = expand_home(font);
		if (g_file_test(direct, G_FILE_TEST_IS_REGULAR)) {
			return direct;
		}
		g_free(direct);
		return NULL;
	}

	for (guint index = 0; index < json_array_get_length(fontpath); index++) {
		const gchar *entry = json_array_get_string_element(fontpath, index);
		if (entry == NULL) {
			continue; // not a string: nothing sensible to search
		}
		gchar *dir = expand_home(entry);
		gchar *check_file = g_build_filename(dir, font, NULL);
		g_free(dir);
		if (g_file_test(check_file, G_FILE_TEST_IS_REGULAR)) {
			return check_file;
		}
		g_free(check_file);
	}

	return NULL;
}

// $XDG_CONFIG_HOME/curses-clock/config.json, or ~/.config/curses-clock/config.json
// when XDG_CONFIG_HOME isn't set; caller frees the result
gchar *user_config_path() {
	return g_build_filename(g_get_user_config_dir(), "curses-clock", "config.json", NULL);
}

// Write the built-in default config to user_config_path(), creating the
// directory if needed, so there's something to start editing from. An
// existing file is left alone unless force is set. Returns an exit status.
int write_default_config(gboolean force) {
	gchar *path = user_config_path();
	gchar *dir = g_path_get_dirname(path);
	int status = EXIT_FAILURE;

	if (!force && g_file_test(path, G_FILE_TEST_EXISTS)) {
		fprintf(stderr, "ERROR: %s already exists, add --force to overwrite it\n", path);
	} else if (g_mkdir_with_parents(dir, 0755) != 0) {
		fprintf(stderr, "ERROR: unable to create %s: %s\n", dir, g_strerror(errno));
	} else {
		// round-trip through json-glib so the file comes out pretty-printed
		// instead of as the one long line default_config really is
		JsonParser *parser = json_parser_new();
		GError *error = NULL;

		if (!json_parser_load_from_data(parser, default_config, -1, &error)) {
			fprintf(stderr, "ERROR: unable to parse built-in config: %s\n", error->message);
			g_error_free(error);
		} else {
			JsonGenerator *gen = json_generator_new();
			json_generator_set_root(gen, json_parser_get_root(parser));
			json_generator_set_pretty(gen, TRUE);
			json_generator_set_indent(gen, 2);
			json_generator_set_indent_char(gen, ' ');
			gchar *json = json_generator_to_data(gen, NULL);
			gchar *contents = g_strconcat(json, "\n", NULL);

			if (!g_file_set_contents(path, contents, -1, &error)) {
				fprintf(stderr, "ERROR: unable to write %s: %s\n", path, error->message);
				g_error_free(error);
			} else {
				printf("wrote default config to %s\n", path);
				status = EXIT_SUCCESS;
			}

			g_free(contents);
			g_free(json);
			g_object_unref(gen);
		}
		g_object_unref(parser);
	}

	g_free(dir);
	g_free(path);
	return status;
}

// Parse the user's config file if there is one. Returns the parser (which
// owns *obj) or NULL with *obj set to NULL when there's no config file.
// A config that exists but won't parse is fatal: better to say so than to
// quietly ignore it and leave someone wondering why their timezones vanished.
JsonParser *load_user_config(JsonObject **obj) {
	gchar *path = user_config_path();
	GError *error = NULL;

	*obj = NULL;
	if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
		printf("no config at %s, using the built-in default\n", path);
		g_free(path);
		return NULL;
	}

	JsonParser *parser = json_parser_new();
	if (!json_parser_load_from_file(parser, path, &error)) {
		// json-glib's message leads with "file:line:column:" already
		fprintf(stderr, "ERROR: unable to parse config: %s\n", error->message);
		g_error_free(error);
		g_object_unref(parser);
		g_free(path);
		exit(EXIT_FAILURE);
	}

	JsonNode *root = json_parser_get_root(parser);
	if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
		fprintf(stderr, "ERROR: config %s must be a JSON object ({ ... })\n", path);
		g_object_unref(parser);
		g_free(path);
		exit(EXIT_FAILURE);
	}

	printf("using config %s\n", path);
	*obj = json_node_get_object(root);
	g_free(path);
	return parser;
}

// A config setting: the user's value when they gave one of the right type,
// otherwise the built-in default. Settings the user leaves out fall back
// one at a time, so a config with just "timezones" still gets a font.
JsonNode *config_member(JsonObject *user, JsonObject *defaults, const gchar *name, JsonNodeType type) {
	if (user != NULL && json_object_has_member(user, name)) {
		JsonNode *node = json_object_get_member(user, name);
		if (JSON_NODE_TYPE(node) == type &&
		    (type != JSON_NODE_VALUE || json_node_get_value_type(node) == G_TYPE_STRING)) {
			return node;
		}
		fprintf(stderr, "WARNING: config setting \"%s\" should be %s, using the default\n",
		        name, type == JSON_NODE_ARRAY ? "an array of strings" : "a string");
	}
	return json_object_get_member(defaults, name);
}

void initializations() {
	JsonParser *default_parser, *user_parser;
	JsonObject *defaultObj, *userObj;
	GError *error;
	JsonArray *fontpath;

	// log to file, but only if CCLOCK_DEBUG asked for it
	open_debug_log();
	g_log_set_handler(NULL, G_LOG_LEVEL_WARNING | G_LOG_LEVEL_MESSAGE | G_LOG_LEVEL_INFO | G_LOG_LEVEL_DEBUG,
	                  LogToFile, NULL);

	// parse JSON: the built-in default always, plus the user's config if any
#if !defined(GLIB_VERSION_2_36)
	g_type_init();
#endif
	default_parser = json_parser_new();

	error = NULL;
	if (!json_parser_load_from_data(default_parser, default_config, -1, &error)) {
		g_print("Unable to parse built-in config: %s\n", error->message);
		g_print("%s\n", default_config);
		g_error_free(error);
		g_object_unref(default_parser);
		exit(EXIT_FAILURE);
	}
	defaultObj = json_node_get_object(json_parser_get_root(default_parser));

	user_parser = load_user_config(&userObj);

	// get font
	const gchar *font = json_node_get_string(config_member(userObj, defaultObj, "font", JSON_NODE_VALUE));

	// get fontpath
	fontpath = json_node_get_array(config_member(userObj, defaultObj, "fontpath", JSON_NODE_ARRAY));

	// find the font: first match in fontpath wins
	gchar *font_file = find_font(font, fontpath);
	if (font_file == NULL) {
		fprintf(stderr, "ERROR: unable to find font %s, searched:\n", font);
		for (guint index = 0; index < json_array_get_length(fontpath); index++) {
			const gchar *entry = json_array_get_string_element(fontpath, index);
			if (entry == NULL) {
				continue;
			}
			gchar *dir = expand_home(entry);
			fprintf(stderr, "\t%s\n", dir);
			g_free(dir);
		}
		exit(EXIT_FAILURE);
	}
	printf("found font=%s\n", font_file);

	// read font in
	read_font(font_file); // exits on its own errors
	g_free(font_file);

	// get timezones
	JsonArray *timezones_handle = json_node_get_array(config_member(userObj, defaultObj, "timezones", JSON_NODE_ARRAY));
	int tz_count = 0;
	for (guint index = 0; index < json_array_get_length(timezones_handle); index++) {
		const gchar *tz = json_array_get_string_element(timezones_handle, index);
		if (tz == NULL || !strlen(tz)) {
			continue;
		}
		if (tz_count >= MAX_TIMEZONES) {
			printf("only %i timezones fit, ignoring the rest\n", MAX_TIMEZONES);
			break;
		}
		// g_time_zone_new() used to turn a typo into UTC without a peep, so
		// the clock showed a mislabeled zone. The _identifier version
		// returns NULL instead, which lets us say what went wrong.
		GTimeZone *zone = g_time_zone_new_identifier(tz);
		if (zone == NULL) {
			fprintf(stderr, "unknown timezone \"%s\", skipping\n", tz);
			continue;
		}
		zones[tz_count++] = zone;
	}
	zones[tz_count] = NULL;
	printf("displaying %i timezones\n", tz_count);

	// clean up
	if (user_parser != NULL) {
		g_object_unref(user_parser);
	}
	g_object_unref(default_parser);
}

void big_display(int x, int y, char *string_small, short color) {
	int maxi = columns / (myfont.width + 1);

	g_debug("big_display(%i,%i,\"%s\",%i)", x, y, string_small, color);

	attron(COLOR_PAIR(color));

	for (int line = 0; line < myfont.height; line++) {
		for (int i = 0; i < strlen(string_small) && i < maxi; i++) {
			guint16 raw_segment = get_segment(string_small[i], line);

			static char b[99];
			b[0] = '\0';

			int segment = 0;

			int z = top_bit_mask(); // loop counter but contains the value for the current bit

			g_debug("got segment %04x for line %i on character %c, z=%i", raw_segment, line, string_small[i], z);

			for (/* above */; z > 0; z >>= 1) {
				if ((raw_segment & z) == z) {
					int this_y = segment + y + i * (myfont.width + 1);
					mvprintw(x, this_y, " ", b);
				}
				segment++;
			}

			int this_y = y + i * (myfont.width + 1);
			mvprintw(x, this_y, "%s", b);
		}
		x++;
	}
	attroff(COLOR_PAIR(color));
}

// screen columns a string takes up when drawn by big_display()
int big_width(const char *s) {
	return strlen(s) * (myfont.width + 1);
}

// does the window have room for the big HH:MM:SS clock plus its date line?
gboolean big_fits() {
	return big_width("00:00:00") <= columns && 2 + myfont.height + 1 <= rows;
}

// starting column to center something w columns wide, never off the left edge
int center_col(int w) {
	return MAX(0, (columns - w) / 2);
}

// big digits for the local time and each timezone that fits
void draw_big() {
	GDateTime *date = g_date_time_new_now_local();

	gchar *time_string = g_date_time_format(date, "%H:%M:%S");
	big_display(2, center_col(big_width(time_string)), time_string, COLOR_RED);
	g_free(time_string);

	gchar *day = g_date_time_format(date, "%Z UTC%z %a %e %b %Y");
	mvprintw(2 + myfont.height, center_col(strlen(day)), "%s", day);
	g_free(day);
	g_date_time_unref(date);

	int top_line = 2 + myfont.height + 2;
	for (guint index = 0; zones[index] != NULL; index++) {
		if (top_line + myfont.height < rows) {
			GDateTime *zoned = g_date_time_new_now(zones[index]);
			gchar *zoned_time = g_date_time_format(zoned, "%H:%M");
			big_display(top_line, center_col(big_width(zoned_time)), zoned_time, COLOR_BLUE);
			top_line += myfont.height;
			g_free(zoned_time);

			gchar *zoned_day = g_date_time_format(zoned, "%Z UTC%z %a %e %b %Y");
			mvprintw(top_line, center_col(strlen(zoned_day)), "%s", zoned_day);
			top_line += 2;
			g_free(zoned_day);

			g_date_time_unref(zoned);
		}
	}
}

// plain text fallback for windows too small for the big digits
void draw_plain() {
	GDateTime *date = g_date_time_new_now_local();
	gchar *line = g_date_time_format(date, "%H:%M:%S %Z UTC%z %a %e %b %Y");
	mvprintw(0, center_col(strlen(line)), "%s", line);
	g_free(line);
	g_date_time_unref(date);

	int top_line = 2;
	for (guint index = 0; zones[index] != NULL && top_line < rows; index++) {
		GDateTime *zoned = g_date_time_new_now(zones[index]);
		gchar *zoned_line = g_date_time_format(zoned, "%H:%M %Z UTC%z %a %e %b %Y");
		mvprintw(top_line, center_col(strlen(zoned_line)), "%s", zoned_line);
		top_line++;
		g_free(zoned_line);
		g_date_time_unref(zoned);
	}
}

// wait until the next second ticks over, returning early if the window
// gets resized; ncurses turns SIGWINCH into KEY_RESIZE from getch().
// Returns FALSE when the user hits a key and the clock should quit.
gboolean wait_for_tick() {
	while (1) {
		gint64 now_ms = g_get_real_time() / 1000;
		int left = 1000 - (int)(now_ms % 1000);
		timeout(left);

		int ch = getch();
		if (ch == KEY_RESIZE) {
			getmaxyx(stdscr, rows, columns);
			return TRUE;
		}
		if (ch == ERR) {
			return TRUE; // timed out: time for the next second
		}
		return FALSE; // any other key (q, space, whatever) quits
	}
}

void display_clock() {
	gboolean running = TRUE;

	while (running) {
		erase();
		if (big_fits()) {
			draw_big();
		} else {
			draw_plain();
		}
		refresh(); // Print it on to the real screen

		running = wait_for_tick();
	}
}

int main(int argc, char **argv) {
	gboolean write_config = FALSE;
	gboolean force = FALSE;
	GOptionEntry entries[] = {
	    {"write-config", 0, 0, G_OPTION_ARG_NONE, &write_config,
	     "Write the built-in default config to the user config file and exit", NULL},
	    {"force", 0, 0, G_OPTION_ARG_NONE, &force,
	     "With --write-config, overwrite an existing config file", NULL},
	    {NULL}};
	GOptionContext *context = g_option_context_new("- a big curses clock");
	GError *error = NULL;

	g_option_context_add_main_entries(context, entries, NULL);
	if (!g_option_context_parse(context, &argc, &argv, &error)) {
		fprintf(stderr, "%s: %s\n", g_get_prgname(), error->message);
		fprintf(stderr, "Try '%s --help' for more information.\n", g_get_prgname());
		g_error_free(error);
		g_option_context_free(context);
		return EXIT_FAILURE;
	}
	g_option_context_free(context);

	if (argc > 1) {
		fprintf(stderr, "%s: unexpected argument \"%s\"\n", g_get_prgname(), argv[1]);
		return EXIT_FAILURE;
	}
	if (force && !write_config) {
		fprintf(stderr, "%s: --force only makes sense with --write-config\n", g_get_prgname());
		return EXIT_FAILURE;
	}
	if (write_config) {
		return write_default_config(force);
	}

	printf("Welcome to Curses Clock\n");                      // Print welcome message
	printf("https://github.com/chicks-net/curses-clock\n\n"); // Print source URL

	initializations();
	initscr();            // Start curses mode
	cbreak();             // hand us keys as they're typed, no waiting for Enter
	noecho();             // and don't splat them on the screen
	keypad(stdscr, TRUE); // deliver KEY_RESIZE (and friends) from getch()

	// color or death!
	if (has_colors() == FALSE) {
		endwin();
		printf("no colors, no clock!");
		exit(64);
	}
	start_color();

	// color pairs for the clock digits: black on each of the 8 basic colors.
	// Pair 0 is reserved for the terminal default and can't be changed, so
	// start at 1 (COLOR_RED) and the pair number matches the color number.
	for (short c = 1; c < 8; c++) {
		init_pair(c, COLOR_BLACK, c);
	}

	getmaxyx(stdscr, rows, columns);                          // get current window size
	printw("Welcome to Curses Clock\n\n");                    // Reprint welcome message
	printw("https://github.com/chicks-net/curses-clock\n\n"); // Print source URL
	printw("\ninitializations complete\n");
	printw("(rows=%i columns=%i)\n", rows, columns);
	refresh(); // Print it on to the real screen
	sleep(1);

	display_clock(); // show the clock

	endwin(); // End curses mode

	for (guint index = 0; zones[index] != NULL; index++) {
		g_time_zone_unref(zones[index]);
	}

	if (logfile != NULL) {
		fclose(logfile);
	}

	printf("exiting because the user hit a key\n");

	return 0;
}
