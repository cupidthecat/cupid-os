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
#include "browser/main.cc"
#include "browser/util.cc"
#include "browser/url.cc"
#include "browser/url_hash.cc"
#include "browser/net.cc"
#include "browser/dom.cc"
#include "browser/js_lex.cc"
#include "browser/js_dom.cc"
#include "browser/js_values.cc"
#include "browser/js_interp.cc"
#include "browser/js_selftest.cc"
#include "browser/js_parse.cc"
#include "browser/parser.cc"
#include "browser/css.cc"
#include "browser/woff.cc"
#include "browser/woff2.cc"
#include "browser/font_face.cc"
#include "browser/image.cc"
#include "browser/style.cc"
#include "browser/style_properties.cc"
#include "browser/style_cascade.cc"
#include "browser/render_tree.cc"
#include "browser/layout.cc"
#include "browser/paint.cc"
#include "browser/nav.cc"
#include "browser/input.cc"
// clang-format on

void main() {
    browser_main();
}
