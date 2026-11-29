// Blackjack — a GTK4 (gtkmm) desktop game.
// Build: make      Run: ./blackjack
//
// Rules: 6-deck shoe, dealer stands on all 17s, blackjack pays 3:2,
// double down on any first two cards.

#include <giomm/application.h>
#include <glib-unix.h>
#include <glib.h>
#include <gtkmm/application.h>

#include <csignal>

#include "ui/blackjack_window.h"

int main(int argc, char* argv[]) {
    auto app = Gtk::Application::create("com.example.blackjack", Gio::Application::Flags::NON_UNIQUE);

    // Ctrl+C in the terminal (or a plain kill) quits cleanly.
    auto quit = [](gpointer data) -> gboolean {
        static_cast<Gtk::Application*>(data)->quit();
        return G_SOURCE_REMOVE;
    };
    g_unix_signal_add(SIGINT, quit, app.get());
    g_unix_signal_add(SIGTERM, quit, app.get());
    return app->make_window_and_run<BlackjackWindow>(argc, argv);
}
