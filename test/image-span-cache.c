/* Differential test for image fill coverage reuse. SPDX-License-Identifier: LGPL-2.1-only OR MPL-1.1 */
#include <cairo.h>
#include <stdio.h>
#include <string.h>

#define WIDTH 104
#define HEIGHT 84
#define BYTES (WIDTH * HEIGHT * 4)
#define CASES 256
#define FRAMES 16

static void
rounded (cairo_t *cr, double x, double y, double w, double h, double r)
{
    double k = r * .55228475;
    cairo_move_to (cr, x + r, y);
    cairo_line_to (cr, x + w - r, y);
    cairo_curve_to (cr, x + w - r + k, y, x + w, y + r - k, x + w, y + r);
    cairo_line_to (cr, x + w, y + h - r);
    cairo_curve_to (cr, x + w, y + h - r + k, x + w - r + k, y + h, x + w - r, y + h);
    cairo_line_to (cr, x + r, y + h);
    cairo_curve_to (cr, x + r - k, y + h, x, y + h - r + k, x, y + h - r);
    cairo_line_to (cr, x, y + r);
    cairo_curve_to (cr, x, y + r - k, x + r - k, y, x + r, y);
    cairo_close_path (cr);
}

static int
paint (cairo_surface_t *target, int n, int step, unsigned char *out)
{
    cairo_t *cr = cairo_create (target);
    int i, w = 48 + n % 20;
    double radius = 3.0 + n % 8;
    cairo_antialias_t aa[] = { CAIRO_ANTIALIAS_GRAY, CAIRO_ANTIALIAS_NONE,
			       CAIRO_ANTIALIAS_FAST, CAIRO_ANTIALIAS_DEFAULT };

    cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba (cr, step / 16., .3, .7, step & 1 ? .45 : 1.);
    cairo_paint (cr);
    cairo_set_operator (cr, CAIRO_OPERATOR_OVER);
    cairo_set_antialias (cr, aa[n % 4]);
    if (n & 4) {
	cairo_rectangle (cr, 5, 5, 88, 65);
	cairo_clip (cr);
    }
    if (n & 8) {
	cairo_translate (cr, n % 3 - 1, 0);
	cairo_rectangle (cr, 0, 0, 44, 84);
	cairo_rectangle (cr, 46, 0, 46, 84);
	cairo_clip (cr);
    }
    cairo_translate (cr, 3 + (step * 7) % 16 + (step == 8 ? .5 : .25),
		     6 + (step * 3) % 12 + (n % 5) * .125);
    cairo_set_tolerance (cr, step == 7 ? .5 : .1);
    if (n & 16) {
	rounded (cr, 0, 0, w, 40, radius + (step == 6 ? .25 : 0));
	cairo_clip (cr);
    }
    if (step == 9)
	cairo_set_antialias (cr, aa[(n + 1) % 4]);
    cairo_set_source_rgba (cr, .9, step / 16., .6, step % 3 ? .95 : 1.);
    if (n & 32) {
	cairo_arc (cr, 34, 26, 24, 0, 6.283185307179586);
    } else {
	rounded (cr, -1, -1, w + 2, 43, radius);
	if (n & 64)
	    rounded (cr, 0, 1, w, 40, radius + (step == 10 ? .5 : 0));
    }
    if (n & 128) {
	for (i = 0; i < 40; i++)
	    cairo_line_to (cr, (i * 7) % w, i);
    }
    cairo_set_fill_rule (cr, step == 11 ? CAIRO_FILL_RULE_WINDING : CAIRO_FILL_RULE_EVEN_ODD);
    if (step == 12)
	cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
    cairo_fill (cr);
    if (cairo_status (cr) != CAIRO_STATUS_SUCCESS) {
	cairo_destroy (cr);
	return 1;
    }
    cairo_destroy (cr);
    cairo_surface_flush (target);
    memcpy (out, cairo_image_surface_get_data (target), BYTES);
    return 0;
}

/* More distinct keys than slots, then reuse the original keys in reverse. */
static int
evict (void)
{
    static unsigned char reference[48][BYTES], result[BYTES];
    cairo_surface_t *surface;
    int i, j, n;

    for (i = 0; i < 48; i++) {
	surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
	n = (i / 8) * 16 + i % 8;
	if (paint (surface, n, 3, reference[i]))
	    return 1;
	cairo_surface_destroy (surface);
	cairo_debug_reset_static_data ();
    }
    surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
    for (j = 0; j < 96; j++) {
	int repeat;
	i = j < 48 ? j : 95 - j;
	n = (i / 8) * 16 + i % 8;
	for (repeat = 0; repeat < 3; repeat++) {
	    if (paint (surface, n, 3, result) || memcmp (reference[i], result, BYTES)) {
		fprintf (stderr, "Eviction mismatch at %d\n", j);
		return 1;
	    }
	}
    }
    cairo_surface_destroy (surface);
    cairo_debug_reset_static_data ();
    return 0;
}

int
main (int argc, char **argv)
{
    static unsigned char reference[FRAMES][BYTES], result[BYTES];
    cairo_surface_t *surface;
    int n, step, pass;
    int dump = argc == 2 && strcmp (argv[1], "--dump") == 0;

    for (n = 0; n < CASES; n++) {
	for (step = 0; step < FRAMES; step++) {
	    surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
	    if (paint (surface, n, step, reference[step]))
		return 1;
	    cairo_surface_destroy (surface);
	    cairo_debug_reset_static_data ();
	}

	surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
	for (pass = 0; pass < 2; pass++) {
	    for (step = 0; step < FRAMES; step++) {
		if (step == 13) {
		    cairo_surface_destroy (surface);
		    surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, WIDTH, HEIGHT);
		}
		if (paint (surface, n, step, result))
		    return 1;
		if (memcmp (result, reference[step], BYTES)) {
		    fprintf (stderr, "Mismatch at case %d pass %d frame %d\n", n, pass, step);
		    return 1;
		}
		if (dump && fwrite (result, 1, BYTES, stdout) != BYTES)
		    return 1;
	    }
	}
	cairo_surface_destroy (surface);
	cairo_debug_reset_static_data ();
    }
    return evict ();
}
