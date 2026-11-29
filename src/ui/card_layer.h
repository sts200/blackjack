#pragma once

#include <glibmm/refptr.h>
#include <gtkmm/snapshot.h>
#include <gtkmm/widget.h>

#include <functional>

// A transparent widget laid over the (static) table that draws everything
// that changes: cards, chips, labels. It renders through GTK's snapshot API;
// each card is a pre-rendered texture that the GPU moves, rotates and scales,
// so animation frames stay cheap even at high refresh rates and HiDPI sizes.
class CardLayer : public Gtk::Widget {
public:
    std::function<void(const Glib::RefPtr<Gtk::Snapshot>&, int, int)> paint;

protected:
    void snapshot_vfunc(const Glib::RefPtr<Gtk::Snapshot>& snapshot) override {
        if (paint) paint(snapshot, get_width(), get_height());
    }
};
