#include "batto/linux/flyout_window.h"

#include <gtk/gtk.h>
#include <gtk4-layer-shell/gtk4-layer-shell.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace batto::lx {
namespace {

// Distance above the panel's exclusive zone, where layer-shell puts the card. A floating Plasma panel draws its
// bar this far above that zone; with a solid panel the card simply sits a little higher.
constexpr int kCardGap = 8;
constexpr int kRingSize = 24;
constexpr int kIconPixelSize = 14;
constexpr double kRingStroke = 4.0;
constexpr double kTrackAlpha = 0.18;
constexpr double kFullTurn = 2.0 * M_PI;
constexpr double kStartAngle = -M_PI / 2.0;  // 12 o'clock
constexpr double kPercentScale = 100.0;
constexpr int kHexDigits = 2;
constexpr int kHexBase = 16;
constexpr int kWindowWidth = 200;
constexpr const char* kFallbackIcon = "bluetooth";
constexpr const char* kEmptyText = "Nenhum dispositivo conectado";
constexpr int kEmptyMargin = 12;
constexpr int kEmptyMaxChars = 20;  // wraps instead of widening the card past kWindowWidth
constexpr double kEmptyOpacity = 0.7;

struct RingColour {
    double r = 0;
    double g = 0;
    double b = 0;
};

RingColour ParseColour(const std::string& hex) {
    // "#RRGGBB" from GetHexColor.
    auto byteAt = [&hex](size_t at) {
        int value = 0;
        for (size_t i = 0; i < kHexDigits; ++i) {
            const char c = hex[at + i];
            int digit = 0;
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
            value = value * kHexBase + digit;
        }
        return value / 255.0;
    };
    if (hex.size() < 7) return RingColour{0.5, 0.5, 0.5};
    return RingColour{byteAt(1), byteAt(3), byteAt(5)};
}

const char* IconFor(DeviceType type) {
    switch (type) {
        case DeviceType::Headphones: return "audio-headphones";
        case DeviceType::Headset: return "audio-headset";
        case DeviceType::Speaker: return "audio-speakers";
        case DeviceType::Mouse: return "input-mouse";
        case DeviceType::Keyboard: return "input-keyboard";
        case DeviceType::Gamepad: return "input-gaming";
        case DeviceType::Phone: return "phone";
        case DeviceType::Pen: return "input-tablet";
        default: return kFallbackIcon;
    }
}

// Ring data lives with its drawing area and is freed with it.
struct RingData {
    std::optional<int> level;
    RingColour colour;
};

void DrawRing(GtkDrawingArea* /*area*/, cairo_t* cr, int width, int height, gpointer userData) {
    auto* data = static_cast<RingData*>(userData);
    const double cx = width / 2.0;
    const double cy = height / 2.0;
    const double radius = (std::min(width, height) - kRingStroke) / 2.0;

    cairo_set_line_width(cr, kRingStroke);
    cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, kTrackAlpha);
    cairo_arc(cr, cx, cy, radius, 0, kFullTurn);
    cairo_stroke(cr);

    if (data->level && *data->level > 0) {
        const double fraction = std::fmin(*data->level, static_cast<int>(kPercentScale)) / kPercentScale;
        cairo_set_source_rgb(cr, data->colour.r, data->colour.g, data->colour.b);
        cairo_arc(cr, cx, cy, radius, kStartAngle, kStartAngle + kFullTurn * fraction);
        cairo_stroke(cr);
    }
}

void FreeRingData(gpointer userData) {
    delete static_cast<RingData*>(userData);
}

GtkWidget* BuildRow(const FlyoutRow& row) {
    GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(line, 10);
    gtk_widget_set_margin_end(line, 10);
    gtk_widget_set_margin_top(line, 5);
    gtk_widget_set_margin_bottom(line, 5);
    gtk_widget_set_valign(line, GTK_ALIGN_CENTER);

    GtkWidget* ring = gtk_drawing_area_new();
    gtk_widget_set_size_request(ring, kRingSize, kRingSize);
    auto* data = new RingData{row.level, ParseColour(row.colorHex)};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(ring), DrawRing, data, FreeRingData);
    gtk_box_append(GTK_BOX(line), ring);

    GtkWidget* icon = gtk_image_new_from_icon_name(IconFor(row.type));
    gtk_image_set_pixel_size(GTK_IMAGE(icon), kIconPixelSize);
    gtk_box_append(GTK_BOX(line), icon);

    GtkWidget* texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(texts, TRUE);
    gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
    char* name = g_markup_printf_escaped("<b>%s</b>", row.name.c_str());
    GtkWidget* nameLabel = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(nameLabel), name);
    gtk_label_set_xalign(GTK_LABEL(nameLabel), 0.0f);
    g_free(name);
    gtk_box_append(GTK_BOX(texts), nameLabel);

    gtk_box_append(GTK_BOX(line), texts);

    const std::string percent = row.level ? std::to_string(*row.level) + "%" : std::string("--");
    char* percentMarkup = g_markup_printf_escaped("<span foreground=\"%s\" weight=\"bold\">%s</span>",
                                                  row.colorHex.c_str(), percent.c_str());
    GtkWidget* percentLabel = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(percentLabel), percentMarkup);
    g_free(percentMarkup);
    gtk_widget_set_valign(percentLabel, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(line), percentLabel);

    return line;
}

}  // namespace

namespace {

// The monitor whose geometry contains the point, or nullptr. Owned by the display: not unreferenced here.
GdkMonitor* MonitorAt(int x, int y) {
    GdkDisplay* display = gdk_display_get_default();
    if (display == nullptr) return nullptr;
    GListModel* monitors = gdk_display_get_monitors(display);
    for (guint i = 0; i < g_list_model_get_n_items(monitors); ++i) {
        auto* monitor = static_cast<GdkMonitor*>(g_list_model_get_item(monitors, i));
        GdkRectangle geometry{};
        gdk_monitor_get_geometry(monitor, &geometry);
        g_object_unref(monitor);
        const bool inside = x >= geometry.x && x < geometry.x + geometry.width && y >= geometry.y &&
                            y < geometry.y + geometry.height;
        if (inside) return monitor;
    }
    return nullptr;
}

}  // namespace

FlyoutWindow::FlyoutWindow() {
    window_ = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(window_), kTitle);
    gtk_window_set_decorated(GTK_WINDOW(window_), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(window_), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(window_), kWindowWidth, -1);

    // Layer-shell: the card is an overlay anchored to the bottom-left; PlaceAbove sets its margins.
    layered_ = gtk_layer_is_supported();
    if (layered_) {
        gtk_layer_init_for_window(GTK_WINDOW(window_));
        gtk_layer_set_namespace(GTK_WINDOW(window_), "batto-flyout");
        gtk_layer_set_layer(GTK_WINDOW(window_), GTK_LAYER_SHELL_LAYER_OVERLAY);
        gtk_layer_set_anchor(GTK_WINDOW(window_), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
        gtk_layer_set_anchor(GTK_WINDOW(window_), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
        // The card opens on hover: with any other mode KWin gives it the keyboard focus of the window in use.
        gtk_layer_set_keyboard_mode(GTK_WINDOW(window_), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    }

    rows_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(window_), rows_);

    GtkEventController* motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "enter", G_CALLBACK(+[](GtkEventControllerMotion*, double, double, gpointer data) {
        auto* self = static_cast<FlyoutWindow*>(data);
        if (self->onHover_) self->onHover_(true);
    }), this);
    g_signal_connect(motion, "leave", G_CALLBACK(+[](GtkEventControllerMotion*, gpointer data) {
        auto* self = static_cast<FlyoutWindow*>(data);
        if (self->onHover_) self->onHover_(false);
    }), this);
    gtk_widget_add_controller(window_, motion);
}

FlyoutWindow::~FlyoutWindow() {
    gtk_window_destroy(GTK_WINDOW(window_));
}

void FlyoutWindow::SetRows(const std::vector<FlyoutRow>& rows) {
    GtkWidget* child = gtk_widget_get_first_child(rows_);
    while (child != nullptr) {
        GtkWidget* next = gtk_widget_get_next_sibling(child);
        gtk_box_remove(GTK_BOX(rows_), child);
        child = next;
    }
    for (const FlyoutRow& row : rows) gtk_box_append(GTK_BOX(rows_), BuildRow(row));

    // Without a line of text an empty card looks like a blank box, as if it had not finished drawing.
    if (rows.empty()) {
        GtkWidget* empty = gtk_label_new(kEmptyText);
        gtk_label_set_wrap(GTK_LABEL(empty), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(empty), kEmptyMaxChars);
        gtk_label_set_justify(GTK_LABEL(empty), GTK_JUSTIFY_CENTER);
        gtk_widget_set_margin_start(empty, kEmptyMargin);
        gtk_widget_set_margin_end(empty, kEmptyMargin);
        gtk_widget_set_margin_top(empty, kEmptyMargin);
        gtk_widget_set_margin_bottom(empty, kEmptyMargin);
        gtk_widget_set_opacity(empty, kEmptyOpacity);
        gtk_box_append(GTK_BOX(rows_), empty);
    }
}

void FlyoutWindow::PlaceAbove(int anchorX, int anchorY) {
    if (!layered_) return;
    GdkMonitor* monitor = MonitorAt(anchorX, anchorY);
    if (monitor == nullptr) return;
    GdkRectangle geometry{};
    gdk_monitor_get_geometry(monitor, &geometry);
    gtk_layer_set_monitor(GTK_WINDOW(window_), monitor);

    // The left margin is relative to the monitor. The bottom one is relative to the panel: the compositor moves
    // a surface with no exclusive zone out of the panel's, so the panel height never enters this sum.
    const int maxLeft = std::max(0, geometry.width - kWindowWidth);
    const int left = std::clamp(anchorX - geometry.x - kWindowWidth / 2, 0, maxLeft);
    gtk_layer_set_margin(GTK_WINDOW(window_), GTK_LAYER_SHELL_EDGE_LEFT, left);
    gtk_layer_set_margin(GTK_WINDOW(window_), GTK_LAYER_SHELL_EDGE_BOTTOM, kCardGap);
}

void FlyoutWindow::Show() {
    gtk_widget_set_visible(window_, TRUE);
}

void FlyoutWindow::Hide() {
    gtk_widget_set_visible(window_, FALSE);
}

}  // namespace batto::lx
