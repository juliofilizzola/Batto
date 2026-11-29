using Avalonia.Media;

namespace Batto.Linux.Theming;

/// <summary>
/// The colours of the light and dark themes, keyed by the resource names the XAML refers to.
/// Pure data: it needs no running application, so it can be tested on its own.
/// </summary>
public static class ThemePalette
{
    /// <summary>Highest transparency the slider allows, in percent.</summary>
    public const int MaxSurfaceTransparency = 100;

    public const string WindowBackgroundKey = "WindowBgBrush";
    public const string ChromeKey = "ChromeBrush";

    private const byte MinimumAlpha = 1;
    private const double OpaqueAlpha = 255;
    private const int PercentBase = 100;

    /// <summary>
    /// Builds every colour for one theme. The level changes the window background and the top bars;
    /// the cards and buttons stay opaque for contrast.
    /// </summary>
    public static IReadOnlyList<(string Key, Color Color)> Build(bool dark, bool transparent, int transparencyPercent)
    {
        byte backgroundAlpha = BackgroundAlpha(transparencyPercent);

        Color window = transparent
            ? WithAlpha(dark ? "#181818" : "#F3F3F3", backgroundAlpha)
            : Color.Parse(dark ? "#181818" : "#F3F3F3");

        // The top of the window (title bar, header and footer) follows the same level as the background.
        Color chrome = transparent
            ? WithAlpha(dark ? "#202020" : "#FFFFFF", backgroundAlpha)
            : Color.Parse(dark ? "#202020" : "#FFFFFF");

        return
        [
            (WindowBackgroundKey, window),
            (ChromeKey, chrome),
            ("SurfaceBrush", Color.Parse(dark ? "#202020" : "#FFFFFF")),
            ("CardBrush", Color.Parse(dark ? "#232323" : "#FFFFFF")),
            ("ElevatedBrush", Color.Parse(dark ? "#2C2C2C" : "#F5F5F5")),
            ("StrokeBrush", Color.Parse(dark ? "#333333" : "#E0E0E0")),
            ("ControlBrush", Color.Parse(dark ? "#3A3A3A" : "#E5E5E5")),
            ("TextBrush", Color.Parse(dark ? "#F3F3F3" : "#1F1F1F")),
            ("TextSecondaryBrush", Color.Parse(dark ? "#D1D5DB" : "#4B5563")),
            ("TextMutedBrush", Color.Parse(dark ? "#9CA3AF" : "#6B7280")),
            ("AccentTextBrush", Color.Parse(dark ? "#60A5FA" : "#1D4ED8")),
            ("AccentChipBrush", Color.Parse(dark ? "#2E384D" : "#DBEAFE")),
        ];
    }

    /// <summary>
    /// Alpha of the window background for a transparency level. It never reaches zero: a fully transparent
    /// pixel lets clicks fall through, so the gaps between the cards stay clickable and draggable even at 100%.
    /// </summary>
    public static byte BackgroundAlpha(int transparencyPercent)
    {
        int percent = Math.Clamp(transparencyPercent, 0, MaxSurfaceTransparency);
        double alpha = Math.Round(OpaqueAlpha * (PercentBase - percent) / PercentBase);
        return (byte)Math.Max(MinimumAlpha, alpha);
    }

    private static Color WithAlpha(string value, byte alpha)
    {
        var color = Color.Parse(value);
        return Color.FromArgb(alpha, color.R, color.G, color.B);
    }
}
