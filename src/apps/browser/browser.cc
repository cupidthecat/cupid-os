// help: Web browser. Renders HTTP and HTTPS pages in a window.
// help: Usage: browser [url]
// help:        browser --selftest
// help:   --selftest checks the Browser's binary64 JavaScript number paths.
// help:   Address bar: Ctrl-L to focus, Enter to go.
// help:   Backspace (page focus): back history.
// help:   Arrow keys / mouse wheel: scroll.
// help:   Click link to navigate.

/**
 * @file browser.cc
 * @brief Launch the browser from the shell.
 *
 * This translation unit includes the browser modules and delegates startup
 * to browser_main.
 */

// Keep implementation fragments in their dependency order.
// clang-format off
#include "/lib/cupidc/browser/main.cc"
#include "/lib/cupidc/browser/util.cc"
#include "/lib/cupidc/browser/url.cc"
#include "/lib/cupidc/browser/url_hash.cc"
#include "/lib/cupidc/browser/net.cc"
#include "/lib/cupidc/browser/dom.cc"
#include "/lib/cupidc/browser/js_lex.cc"
#include "/lib/cupidc/browser/js_dom.cc"
#include "/lib/cupidc/browser/js_values.cc"
#include "/lib/cupidc/browser/js_interp.cc"
#include "/lib/cupidc/browser/js_selftest.cc"
#include "/lib/cupidc/browser/js_parse.cc"
#include "/lib/cupidc/browser/parser.cc"
#include "/lib/cupidc/browser/css.cc"
#include "/lib/cupidc/browser/woff.cc"
#include "/lib/cupidc/browser/woff2.cc"
#include "/lib/cupidc/browser/font_face.cc"
#include "/lib/cupidc/browser/image.cc"
#include "/lib/cupidc/browser/style.cc"
#include "/lib/cupidc/browser/style_properties.cc"
#include "/lib/cupidc/browser/style_cascade.cc"
#include "/lib/cupidc/browser/render_tree.cc"
#include "/lib/cupidc/browser/layout.cc"
#include "/lib/cupidc/browser/paint.cc"
#include "/lib/cupidc/browser/nav.cc"
#include "/lib/cupidc/browser/input.cc"
// clang-format on

void main() {
    browser_main();
}
