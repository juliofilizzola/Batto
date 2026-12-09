#pragma once
#include <functional>
#include <vector>

#include "batto/linux/flyout_model.h"

// Opaque GTK handles.
typedef struct _GtkWidget GtkWidget;

namespace batto::lx {

// The card: one row per connected, visible device. Hidden by default; the service decides when to show it.
// Runs on the loop thread, inside the GtkBridge.
class FlyoutWindow {
public:
    FlyoutWindow();
    ~FlyoutWindow();
    FlyoutWindow(const FlyoutWindow&) = delete;
    FlyoutWindow& operator=(const FlyoutWindow&) = delete;

    // Title the KWin hover script uses to find and place this window.
    static constexpr const char* kTitle = "Batto flyout";

    void SetRows(const std::vector<FlyoutRow>& rows);
    // Positions the card just above the panel, centred on anchorX, on the monitor that contains the point.
    // Coordinates are global (logical), the same ones the KWin script reports.
    void PlaceAbove(int anchorX, int panelTop);
    void Show();
    void Hide();

    void SetOnHover(std::function<void(bool inside)> fn) { onHover_ = std::move(fn); }
    void SetOnEscape(std::function<void()> fn) { onEscape_ = std::move(fn); }

private:
    GtkWidget* window_ = nullptr;
    GtkWidget* rows_ = nullptr;
    bool layered_ = false;  // true when the compositor supports layer-shell
    std::function<void(bool)> onHover_;
    std::function<void()> onEscape_;
};

}  // namespace batto::lx
