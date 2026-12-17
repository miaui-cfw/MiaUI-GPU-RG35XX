#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <msettings.h>

#include "defines.h"
#include "api.h"
#include "utils.h"
#include "i18n.h"
#include "launcherror.h"

#define LE_DIR USERDATA_PATH "/errorlogs"
#define LE_LOG_MAX 16384 // ringlog.elf keeps 8 KB: what's read of a bigger file is its end
#define LE_LINE_MAX 512  // bytes of one display line (a wrapped piece of a log line)

#define LE_COLOR_RED (SDL_Color){0xeb, 0x5a, 0x50}   // killed by a signal: a crash
#define LE_COLOR_AMBER (SDL_Color){0xf0, 0xb4, 0x3c} // any other code
#define LE_COLOR_EDGE (SDL_Color){0x50, 0x50, 0x50}  // the panel's border
#define LE_COLOR_PANEL (SDL_Color){0x2c, 0x2c, 0x2c} // a step above the button pills
#define LE_COLOR_INSET (SDL_Color){0x16, 0x16, 0x16} // the log's box
#define LE_DIM 0xb8   // opacity of the black over the list
#define LE_GAP 7      // panel edge to the log box and the buttons (unscaled)

/** One display line: a piece of the cleaned log, already fitting the panel. */
typedef struct {
    int off, len;
} LE_Line;

/** What fe.sh left, worked out once in LE_open, and the modal's state. */
static struct {
    int code;          // the launch's exit code (128+N: signal N)
    int secs;          // how long it ran
    char cmd[MAX_PATH * 2]; // the command minui queued
    char name[256];    // the game or pak, for the title and the saved file's name
    char* log;         // the cleaned output, NUL-terminated (NULL: none)
    LE_Line* lines;    // log wrapped to the panel
    int count;
    int open;          // the modal is up
    int first;         // the first log line shown
    int saved;         // 0 = the error, 1 = saved, -1 = couldn't save
    char file[128];    // the saved file's name
} le;

/**
 * @brief Short name of a signal, for the detail line and the saved file.
 * @param sig signal number.
 * @return e.g. "SIGSEGV", or "?" for one without a name here.
 */
static const char* le_sigName(int sig) {
    switch (sig) {
        case 1: return "SIGHUP";
        case 2: return "SIGINT";
        case 3: return "SIGQUIT";
        case 4: return "SIGILL";
        case 5: return "SIGTRAP";
        case 6: return "SIGABRT";
        case 7: return "SIGBUS";
        case 8: return "SIGFPE";
        case 9: return "SIGKILL";
        case 11: return "SIGSEGV";
        case 13: return "SIGPIPE";
        case 15: return "SIGTERM";
        default: return "?";
    }
}

/**
 * @brief The plain-language reason for an exit code, for the headline.
 * @param code exit code.
 * @return translated text.
 */
static const char* le_reason(int code) {
    if (code == 126) return T(STR_LE_NOEXEC);
    if (code == 127) return T(STR_LE_NOTFOUND);
    if (code > 128 && code < 160) {
        switch (code - 128) {
            case 4: return T(STR_LE_BADINSN);
            case 6: return T(STR_LE_ABORTED);
            case 7:
            case 11: return T(STR_LE_CRASHED);
            case 8: return T(STR_LE_MATH);
            case 9: return T(STR_LE_KILLED);
            case 15: return T(STR_LE_STOPPED);
            default: return T(STR_LE_SIGNAL);
        }
    }
    return T(STR_LE_FAILED);
}

/**
 * @brief A run time as "3 s", "5 min" or "1 h 02 min".
 * @param secs seconds.
 * @param out buffer.
 * @param size its size.
 */
static void le_duration(int secs, char* out, size_t size) {
    if (secs < 60) snprintf(out, size, "%i s", secs);
    else if (secs < 3600) snprintf(out, size, "%i min", secs / 60);
    else snprintf(out, size, "%i h %02i min", secs / 3600, (secs / 60) % 60);
}

/**
 * @brief The grey line under the headline: a hint for 126/127, the signal for
 *        a crash, else when it closed.
 * @param out buffer.
 * @param size its size.
 */
static void le_detail(char* out, size_t size) {
    char dur[32], after[64];
    le_duration(le.secs, dur, sizeof(dur));
    snprintf(after, sizeof(after), T(STR_LE_AFTER), dur);
    if (le.code == 126) snprintf(out, size, "%s", T(STR_LE_HINT_NOEXEC));
    else if (le.code == 127) snprintf(out, size, "%s", T(STR_LE_HINT_NOTFOUND));
    else if (le.code == 128 + 9) snprintf(out, size, "%s  ·  %s", T(STR_LE_HINT_KILLED), after);
    else if (le.code > 128 && le.code < 160) {
        char sig[64];
        snprintf(sig, sizeof(sig), T(STR_LE_SIG_DETAIL), le.code - 128, le_sigName(le.code - 128));
        snprintf(out, size, "%s  ·  %s", sig, after);
    }
    else snprintf(out, size, T(STR_LE_CLOSED_AFTER), dur);
}

/**
 * @brief Splits the command minui queued (sh '<launch.sh>' ['<rom>'], quoted
 *        with escapeSingleQuotes) into its words.
 * @param cmd the command.
 * @param words where the words go, each NUL-terminated, back to back.
 * @param size size of words.
 * @param argv pointers into words.
 * @param max how many pointers fit.
 * @return the number of words.
 */
static int le_split(const char* cmd, char* words, size_t size, char** argv, int max) {
    int argc = 0;
    size_t o = 0;
    const char* p = cmd;
    while (*p && argc < max && o + 1 < size) {
        while (*p == ' ') p++;
        if (!*p) break;
        argv[argc++] = words + o;
        while (*p && *p != ' ' && o + 1 < size) {
            if (*p == '\'') { // quoted: up to the next quote, as is
                p++;
                while (*p && *p != '\'' && o + 1 < size) words[o++] = *p++;
                if (*p) p++;
            }
            else if (*p == '\\' && p[1]) { // \' between two quoted parts
                words[o++] = p[1];
                p += 2;
            }
            else words[o++] = *p++;
        }
        words[o++] = '\0';
    }
    return argc;
}

/**
 * @brief The name the user knows: the ROM's display name, or the pak's
 *        (its folder without .pak), or the command itself.
 */
static void le_findName(void) {
    char words[MAX_PATH * 2];
    char* argv[4];
    int argc = le_split(le.cmd, words, sizeof(words), argv, 4);
    // getDisplayName copies into 256-byte buffers: give it the last path part only
    if (argc >= 3 && *argv[2]) {
        char* base = strrchr(argv[2], '/');
        base = base ? base + 1 : argv[2];
        if (strlen(base) < sizeof(le.name)) getDisplayName(base, le.name);
    }
    else if (argc >= 2) {
        char* slash = strrchr(argv[1], '/');
        if (slash) *slash = '\0'; // drop "/launch.sh": the pak's folder
        char* base = strrchr(argv[1], '/');
        base = base ? base + 1 : argv[1];
        if (strlen(base) < sizeof(le.name)) getDisplayName(base, le.name);
    }
    else snprintf(le.name, sizeof(le.name), "%s", le.cmd);
    if (!le.name[0]) snprintf(le.name, sizeof(le.name), "%s", le.cmd);
}

/**
 * @brief Makes the raw output printable, in place: ANSI colour codes dropped,
 *        CR and CRLF become one newline, other control bytes a space.
 * @param s the text, NUL-terminated.
 */
static void le_clean(char* s) {
    char* w = s;
    for (char* r = s; *r; r++) {
        unsigned char c = *r;
        if (c == 0x1b) { // ESC [ ... letter
            if (r[1] == '[') {
                r += 2;
                while (*r && !((*r >= 'A' && *r <= 'Z') || (*r >= 'a' && *r <= 'z'))) r++;
                if (!*r) break;
            }
            continue;
        }
        if (c == '\r') {
            if (r[1] != '\n') *w++ = '\n';
            continue;
        }
        *w++ = (c < 0x20 && c != '\n') ? ' ' : c;
    }
    *w = '\0';
}

/**
 * @brief Width of the first len bytes of s in font.
 * @param s text.
 * @param len bytes.
 * @return pixels.
 */
static int le_width(const char* s, int len) {
    char tmp[LE_LINE_MAX + 1];
    if (len > LE_LINE_MAX) len = LE_LINE_MAX;
    memcpy(tmp, s, len);
    tmp[len] = '\0';
    int w = 0;
    TTF_SizeUTF8(font.tiny, tmp, &w, NULL);
    return w;
}

/**
 * @brief Adds one display line.
 * @param off offset in le.log.
 * @param len bytes.
 * @param cap the lines array's capacity, grown here.
 */
static void le_push(int off, int len, int* cap) {
    if (le.count == *cap) {
        int n = *cap ? *cap * 2 : 128;
        LE_Line* grown = realloc(le.lines, n * sizeof(LE_Line));
        if (!grown) return;
        le.lines = grown;
        *cap = n;
    }
    le.lines[le.count++] = (LE_Line){off, len};
}

/**
 * @brief Wraps le.log into display lines no wider than max_w: at the last
 *        space that fits, or mid-word for a word wider than the panel.
 * @param max_w the panel's text width in pixels.
 */
static void le_wrap(int max_w) {
    int cap = 0;
    const char* s = le.log;
    while (*s) {
        const char* end = strchr(s, '\n');
        int len = end ? (int)(end - s) : (int)strlen(s);
        int off = s - le.log;
        if (len == 0) le_push(off, 0, &cap);
        while (len > 0) {
            int take = len < LE_LINE_MAX ? len : LE_LINE_MAX;
            if (le_width(le.log + off, take) > max_w) {
                // the most bytes that fit (binary search), then back to a UTF-8 start
                int lo = 1, hi = take;
                while (lo < hi) {
                    int mid = (lo + hi + 1) / 2;
                    if (le_width(le.log + off, mid) <= max_w) lo = mid;
                    else hi = mid - 1;
                }
                take = lo;
                while (take > 1 && ((unsigned char)le.log[off + take] & 0xc0) == 0x80) take--;
                int sp = take;
                while (sp > take / 2 && le.log[off + sp] != ' ') sp--;
                if (sp > take / 2) take = sp + 1; // break after the space
            }
            le_push(off, take, &cap);
            off += take;
            len -= take;
        }
        s = end ? end + 1 : s + strlen(s);
    }
    while (le.count && le.lines[le.count - 1].len == 0) le.count--; // trailing blank lines
}

/**
 * @brief Reads what fe.sh left: code, seconds and command, then the log.
 * @param max_w the panel's text width, for wrapping.
 * @return 1 if there's an error to show.
 */
static int le_load(int max_w) {
    memset(&le, 0, sizeof(le));
    FILE* f = fopen(LE_ERR_PATH, "r");
    if (!f) return 0;
    char line[32];
    if (fgets(line, sizeof(line), f)) le.code = atoi(line);
    if (fgets(line, sizeof(line), f)) le.secs = atoi(line);
    if (fgets(le.cmd, sizeof(le.cmd), f)) le.cmd[strcspn(le.cmd, "\n")] = '\0';
    fclose(f);
    if (!le.code) return 0;
    le_findName();

    f = fopen(LE_LOG_PATH, "r");
    if (f) {
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        long from = size > LE_LOG_MAX ? size - LE_LOG_MAX : 0;
        fseek(f, from, SEEK_SET);
        le.log = malloc(size - from + 1);
        if (le.log) {
            size_t n = fread(le.log, 1, size - from, f);
            le.log[n] = '\0';
            le_clean(le.log);
            le_wrap(max_w);
        }
        fclose(f);
    }
    return 1;
}

/**
 * @brief Writes the error and the log to LE_DIR/<date>_<name>.txt.
 * @param file gets the file's name (no folder), for the message.
 * @param size its size.
 * @return 1 if written and synced.
 */
static int le_save(char* file, size_t size) {
    mkdir(LE_DIR, 0755);

    char safe[64];
    int o = 0;
    for (const char* p = le.name; *p && o < (int)sizeof(safe) - 1; p++)
        safe[o++] = strchr("/\\:*?\"<>|", *p) ? '_' : *p; // safe on any card reader
    safe[o] = '\0';

    time_t now = time(NULL);
    struct tm* tm = localtime(&now);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", tm);
    snprintf(file, size, "%s_%s.txt", stamp, safe);

    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s/%s", LE_DIR, file);
    FILE* f = fopen(path, "w");
    if (!f) return 0;

    char version[256] = {0};
    if (exists(ROOT_SYSTEM_PATH "/version.txt")) {
        getFile(ROOT_SYSTEM_PATH "/version.txt", version, sizeof(version));
        version[strcspn(version, "\n")] = '\0';
    }
    char date[32], dur[32];
    strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", tm);
    le_duration(le.secs, dur, sizeof(dur));

    fprintf(f, "MiaUI launch error\n");
    fprintf(f, "Date:      %s\n", date);
    fprintf(f, "MiaUI:     %s\n", version);
    fprintf(f, "Command:   %s\n", le.cmd);
    if (le.code > 128 && le.code < 160)
        fprintf(f, "Exit code: %i (signal %i, %s)\n", le.code, le.code - 128, le_sigName(le.code - 128));
    else
        fprintf(f, "Exit code: %i\n", le.code);
    fprintf(f, "Run time:  %s\n\n--- last output ---\n", dur);

    // the raw log, not the cleaned copy: whoever reads it may need every byte
    FILE* in = fopen(LE_LOG_PATH, "r");
    if (in) {
        char buf[1024];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, f);
        fclose(in);
    }
    int ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

/** Where the modal's parts go: fixed once the log is loaded. */
static struct {
    SDL_Rect panel;      // the modal
    SDL_Rect box;        // the log's box in it
    int name_y, code_y, detail_y; // the header's three lines
    int text_x, text_y, text_w, line_h, rows; // the log's lines
    int button_y;        // the buttons' row
} lay;

/**
 * @brief Lays out the modal's widths, which the log's wrapping needs first.
 * @param screen the screen.
 */
static void le_layoutWidths(SDL_Surface* screen) {
    int x0 = SCALE1(PADDING + 5);
    lay.panel.x = x0;
    lay.panel.w = screen->w - x0 * 2;
    lay.box.x = x0 + SCALE1(LE_GAP);
    lay.box.w = lay.panel.w - SCALE1(LE_GAP * 2);
    lay.text_x = lay.box.x + SCALE1(LE_GAP);
    lay.text_w = lay.box.w - SCALE1(LE_GAP * 2 + 6); // room for the scroll bar
    lay.line_h = TTF_FontLineSkip(font.tiny);
}

/**
 * @brief Lays out the heights: as many log lines as there are, up to what
 *        fits on screen, and the panel centred around them.
 * @param screen the screen.
 */
static void le_layoutHeights(SDL_Surface* screen) {
    int head_h = SCALE1(6) + TTF_FontHeight(font.large) + TTF_FontHeight(font.small) + TTF_FontHeight(font.tiny) + SCALE1(4);
    int foot_h = SCALE1(LE_GAP + PILL_SIZE + LE_GAP); // under the box: the buttons
    int pad = SCALE1(4);                              // the box's own top and bottom
    int max_rows = (screen->h - SCALE1(PADDING * 2) - head_h - foot_h - pad * 2) / lay.line_h;
    lay.rows = le.count < 1 ? 1 : le.count;
    if (lay.rows > max_rows) lay.rows = max_rows;

    lay.box.h = lay.rows * lay.line_h + pad * 2;
    if (lay.box.h < SCALE1(PILL_SIZE)) lay.box.h = SCALE1(PILL_SIZE); // the corners' size
    lay.panel.h = head_h + lay.box.h + foot_h;
    lay.panel.y = (screen->h - lay.panel.h) / 2;

    lay.name_y = lay.panel.y + SCALE1(6);
    lay.code_y = lay.name_y + TTF_FontHeight(font.large);
    lay.detail_y = lay.code_y + TTF_FontHeight(font.small);
    lay.box.y = lay.panel.y + head_h;
    lay.text_y = lay.box.y + (lay.box.h - lay.rows * lay.line_h) / 2;
    lay.button_y = lay.box.y + lay.box.h + SCALE1(LE_GAP);
}

/**
 * @brief A rounded rectangle in any colour, the corners those of the pills.
 * @param dst where to draw.
 * @param r the rectangle, at least SCALE1(PILL_SIZE) high and wide.
 * @param color its colour.
 */
static void le_roundRect(SDL_Surface* dst, SDL_Rect r, SDL_Color color) {
    int c = SCALE1(PILL_SIZE / 2); // the pill asset's radius
    GFX_blitAssetColor(ASSET_WHITE_PILL, &(SDL_Rect){0, 0, c, c}, dst, &(SDL_Rect){r.x, r.y}, color);
    GFX_blitAssetColor(ASSET_WHITE_PILL, &(SDL_Rect){c, 0, c, c}, dst, &(SDL_Rect){r.x + r.w - c, r.y}, color);
    GFX_blitAssetColor(ASSET_WHITE_PILL, &(SDL_Rect){0, c, c, c}, dst, &(SDL_Rect){r.x, r.y + r.h - c}, color);
    GFX_blitAssetColor(ASSET_WHITE_PILL, &(SDL_Rect){c, c, c, c}, dst, &(SDL_Rect){r.x + r.w - c, r.y + r.h - c}, color);
    GFX_fillRect(dst, &(SDL_Rect){r.x + c, r.y, r.w - c * 2, c}, color, 255);
    GFX_fillRect(dst, &(SDL_Rect){r.x, r.y + c, r.w, r.h - c * 2}, color, 255);
    GFX_fillRect(dst, &(SDL_Rect){r.x + c, r.y + r.h - c, r.w - c * 2, c}, color, 255);
}

/**
 * @brief The panel: a thin lighter border around it, to stand out of the
 *        dimmed list.
 * @param dst where to draw.
 * @param r the panel.
 */
static void le_panel(SDL_Surface* dst, SDL_Rect r) {
    int b = SCALE1(1);
    le_roundRect(dst, r, LE_COLOR_EDGE);
    le_roundRect(dst, (SDL_Rect){r.x + b, r.y + b, r.w - b * 2, r.h - b * 2}, LE_COLOR_PANEL);
}

/**
 * @brief Width of one button hint pill (button + label), as GFX_blitButtonGroup
 *        draws a group of one.
 * @param button e.g. "A".
 * @param hint its label.
 * @return pixels.
 */
static int le_buttonWidth(char* button, const char* hint) {
    return GFX_getButtonWidth((char*)hint, button) + SCALE1(BUTTON_MARGIN * 2);
}

/**
 * @brief One button hint pill at any place (GFX_blitButtonGroup only draws at
 *        the screen's bottom).
 * @param dst where to draw.
 * @param x left edge.
 * @param y top edge.
 * @param button e.g. "A".
 * @param hint its label.
 */
static void le_button(SDL_Surface* dst, int x, int y, char* button, const char* hint) {
    GFX_blitPill(ASSET_DARK_GRAY_PILL, dst, &(SDL_Rect){x, y, le_buttonWidth(button, hint), SCALE1(PILL_SIZE)});
    GFX_blitButton((char*)hint, button, dst, &(SDL_Rect){x + SCALE1(BUTTON_MARGIN), y + SCALE1(BUTTON_MARGIN)});
}

/**
 * @brief The error: dot + name, code and reason, the grey detail, the log box
 *        (newest line at the bottom, brighter) and the Y / A buttons.
 * @param screen the screen.
 */
static void le_drawError(SDL_Surface* screen) {
    SDL_Rect* p = &lay.panel;
    le_panel(screen, *p);

    int is_signal = le.code > 128 && le.code < 160;
    int left = p->x + SCALE1(11);
    int lh = TTF_FontHeight(font.large);
    GFX_blitAssetSized(ASSET_BUTTON, screen, &(SDL_Rect){left, lay.name_y + (lh - SCALE1(8)) / 2, SCALE1(8), SCALE1(8)},
                       is_signal ? LE_COLOR_RED : LE_COLOR_AMBER); // the buttons' circle, small
    char fit[300];
    int name_x = left + SCALE1(14);
    GFX_truncateText(font.large, le.name, fit, p->x + p->w - SCALE1(11) - name_x, 0);
    GFX_Text t = GFX_renderText(font.large, fit, COLOR_WHITE);
    GFX_blitRenderedText(&t, NULL, screen, name_x, lay.name_y);

    char head[256];
    snprintf(head, sizeof(head), T(STR_LE_CODE), le.code, le_reason(le.code));
    GFX_truncateText(font.small, head, fit, p->w - SCALE1(22), 0);
    t = GFX_renderText(font.small, fit, COLOR_WHITE);
    GFX_blitRenderedText(&t, NULL, screen, left, lay.code_y);
    char detail[256];
    le_detail(detail, sizeof(detail));
    GFX_truncateText(font.tiny, detail, fit, p->w - SCALE1(22), 0);
    t = GFX_renderText(font.tiny, fit, COLOR_GRAY);
    GFX_blitRenderedText(&t, NULL, screen, left, lay.detail_y);

    le_roundRect(screen, lay.box, LE_COLOR_INSET);
    if (!le.count) {
        t = GFX_renderText(font.tiny, T(STR_LE_NO_OUTPUT), COLOR_GRAY);
        GFX_blitRenderedText(&t, NULL, screen, lay.text_x, lay.text_y);
    }
    for (int r = 0; r < lay.rows && le.first + r < le.count; r++) {
        LE_Line* line = &le.lines[le.first + r];
        if (!line->len) continue;
        char buf[LE_LINE_MAX + 1];
        memcpy(buf, le.log + line->off, line->len);
        buf[line->len] = '\0';
        t = GFX_renderText(font.tiny, buf, le.first + r == le.count - 1 ? COLOR_WHITE : COLOR_LIGHT_TEXT);
        GFX_blitRenderedText(&t, &(SDL_Rect){0, 0, lay.text_w, t.h}, screen, lay.text_x, lay.text_y + r * lay.line_h);
    }
    if (le.count > lay.rows) { // scroll bar: where the shown lines are in the whole log
        int bx = lay.box.x + lay.box.w - SCALE1(LE_GAP + 2);
        int by = lay.box.y + SCALE1(6), bh = lay.box.h - SCALE1(12);
        GFX_fillRect(screen, &(SDL_Rect){bx, by, SCALE1(3), bh}, (SDL_Color){0x3c, 0x3c, 0x3c}, 255);
        int th = bh * lay.rows / le.count;
        if (th < SCALE1(10)) th = SCALE1(10);
        int ty = by + (bh - th) * le.first / (le.count - lay.rows);
        GFX_fillRect(screen, &(SDL_Rect){bx, ty, SCALE1(3), th}, COLOR_GRAY, 255);
    }

    le_button(screen, lay.box.x, lay.button_y, "Y", T(STR_LE_SAVE));
    le_button(screen, lay.box.x + lay.box.w - le_buttonWidth("A", T(STR_LE_OK)), lay.button_y, "A", T(STR_LE_OK));
}

/**
 * @brief The result of Y, a smaller modal: where the log went (first line
 *        white, the path grey), or that it couldn't be written; only A.
 * @param screen the screen.
 */
static void le_drawSaved(SDL_Surface* screen) {
    char msg[512];
    if (le.saved > 0) snprintf(msg, sizeof(msg), T(STR_LE_SAVED), le.file);
    else snprintf(msg, sizeof(msg), "%s", T(STR_LE_SAVE_FAILED));
    char* rows[4];
    int count = 0;
    for (char* s = msg; s && count < 4; count++) {
        rows[count] = s;
        s = strchr(s, '\n');
        if (s) *s++ = '\0';
    }

    int mh = TTF_FontHeight(font.medium), th = TTF_FontHeight(font.tiny);
    int text_h = mh + (count - 1) * th;
    SDL_Rect p;
    p.x = SCALE1(PADDING * 2 + 5);
    p.w = screen->w - p.x * 2;
    p.h = SCALE1(12) + text_h + SCALE1(12) + SCALE1(PILL_SIZE + LE_GAP);
    p.y = (screen->h - p.h) / 2;
    le_panel(screen, p);

    int y = p.y + SCALE1(12);
    char fit[300];
    for (int i = 0; i < count; i++) {
        TTF_Font* f = i ? font.tiny : font.medium;
        GFX_truncateText(f, rows[i], fit, p.w - SCALE1(BUTTON_PADDING * 2), 0);
        GFX_Text t = GFX_renderText(f, fit, i ? COLOR_GRAY : COLOR_WHITE);
        GFX_blitRenderedText(&t, NULL, screen, p.x + (p.w - t.w) / 2, y);
        y += i ? th : mh;
    }
    int aw = le_buttonWidth("A", T(STR_LE_OK));
    le_button(screen, p.x + (p.w - aw) / 2, p.y + p.h - SCALE1(PILL_SIZE + LE_GAP), "A", T(STR_LE_OK));
}

/**
 * @brief Frees what LE_open loaded and removes fe.sh's files from /tmp.
 */
static void le_close(void) {
    free(le.log);
    free(le.lines);
    memset(&le, 0, sizeof(le));
    unlink(LE_ERR_PATH);
    unlink(LE_LOG_PATH);
}

int LE_open(SDL_Surface* screen) {
    if (!exists(LE_ERR_PATH)) return 0;
    le_layoutWidths(screen);
    if (!le_load(lay.text_w)) {
        le_close();
        return 0;
    }
    le_layoutHeights(screen);
    le.first = le.count > lay.rows ? le.count - lay.rows : 0; // the end: where it stopped
    le.open = 1;
    return 1;
}

int LE_isOpen(void) {
    return le.open;
}

int LE_input(void) {
    if (PAD_justPressed(BTN_A) || PAD_justPressed(BTN_B)) {
        le_close();
        return 1;
    }
    if (le.saved) return 0;
    if (PAD_justPressed(BTN_Y)) {
        le.saved = le_save(le.file, sizeof(le.file)) ? 1 : -1;
        return 1;
    }
    int first = le.first;
    int page = lay.rows > 1 ? lay.rows - 1 : 1;
    if (PAD_justRepeated(BTN_UP)) first--;
    else if (PAD_justRepeated(BTN_DOWN)) first++;
    else if (PAD_justRepeated(BTN_LEFT)) first -= page;
    else if (PAD_justRepeated(BTN_RIGHT)) first += page;
    if (first > le.count - lay.rows) first = le.count - lay.rows;
    if (first < 0) first = 0;
    if (first == le.first) return 0;
    le.first = first;
    return 1;
}

void LE_draw(SDL_Surface* screen, int show_setting) {
    GFX_fillRect(screen, NULL, COLOR_BLACK, LE_DIM);
    if (le.saved) le_drawSaved(screen);
    else le_drawError(screen);
    if (show_setting) GFX_blitHardwareGroup(screen, show_setting); // the slider being moved stays readable
}
