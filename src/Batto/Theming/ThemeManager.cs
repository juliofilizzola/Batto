using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Effects;
using Batto.Models;
using Microsoft.Win32;

namespace Batto.Theming;

/// <summary>
/// Applies the light/dark theme and the optional transparent window background.
/// The XAML refers to brushes by key (DynamicResource); this class replaces those entries
/// so every open window updates at once.
/// </summary>
public static class ThemeManager
{
    public const string SystemTheme = "System";
    public const string LightTheme = "Light";
    public const string DarkTheme = "Dark";

    /// <summary>Highest transparency the slider allows, in percent.</summary>
    public const int MaxSurfaceTransparency = 100;

    private static AppSettings? _settings;
    private static bool _subscribed;

    /// <summary>Raised after the theme is applied, so windows can update their title bar or be rebuilt.</summary>
    public static event Action? Changed;

    public static bool IsDarkActive { get; private set; } = true;

    /// <summary>
    /// True when the main window should be a layered (per-pixel transparent) window.
    /// A WPF window can only switch this before it is shown, so the window is rebuilt when it changes.
    /// </summary>
    public static bool TransparentActive { get; private set; }

    public static void Initialize(AppSettings settings)
    {
        _settings = settings;
        if (!_subscribed)
        {
            SystemEvents.UserPreferenceChanged += OnUserPreferenceChanged;
            _subscribed = true;
        }

        Apply();
    }

    public static void Apply()
    {
        if (_settings == null || Application.Current == null) return;

        IsDarkActive = ResolveIsDark(_settings.Theme);
        TransparentActive = _settings.UseWindowsTransparency;

        var resources = Application.Current.Resources;
        foreach (var (key, color) in BuildPalette(IsDarkActive, TransparentActive, _settings.SurfaceTransparency))
        {
            var brush = new SolidColorBrush(color);
            brush.Freeze();
            resources[key] = brush;
        }

        // Text on the top bars sits on the see-through background, so it gets a soft glow in the opposite
        // colour to stay readable over any wallpaper. The glow is off on the opaque window.
        var shadow = new DropShadowEffect
        {
            Color = IsDarkActive ? Colors.Black : Colors.White,
            ShadowDepth = 0,
            BlurRadius = 3,
            RenderingBias = RenderingBias.Quality,
            Opacity = TransparentActive ? 1 : 0
        };
        shadow.Freeze();
        resources["TopTextShadow"] = shadow;

        Changed?.Invoke();
    }

    public static bool ResolveIsDark(string theme)
    {
        return theme switch
        {
            LightTheme => false,
            DarkTheme => true,
            _ => !IsWindowsLightModeEnabled()
        };
    }

    private static bool IsWindowsLightModeEnabled()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize");
            if (key?.GetValue("AppsUseLightTheme") is int value)
            {
                return value != 0;
            }
        }
        catch
        {
        }

        return false;
    }

    private static void OnUserPreferenceChanged(object sender, UserPreferenceChangedEventArgs e)
    {
        if (e.Category != UserPreferenceCategory.General && e.Category != UserPreferenceCategory.Color) return;
        if (_settings?.Theme != SystemTheme) return;

        Application.Current?.Dispatcher.BeginInvoke(Apply);
    }

    private static IEnumerable<(string Key, Color Color)> BuildPalette(bool dark, bool transparent, int transparencyPercent)
    {
        // The level changes the window background and the top bars; the cards and buttons stay opaque for contrast.
        int percent = Math.Clamp(transparencyPercent, 0, MaxSurfaceTransparency);

        // A layered window lets clicks fall through fully transparent pixels, so keep alpha at 1 or more:
        // the gaps between cards stay clickable and draggable even at 100%.
        byte backgroundAlpha = (byte)Math.Max(1, Math.Round(255 * (100 - percent) / 100.0));

        Color window = transparent
            ? WithAlpha(dark ? "#181818" : "#F3F3F3", backgroundAlpha)
            : Hex(dark ? "#181818" : "#F3F3F3");

        // The top of the window (title bar and header) follows the same level as the background.
        Color chrome = transparent
            ? WithAlpha(dark ? "#202020" : "#FFFFFF", backgroundAlpha)
            : Hex(dark ? "#202020" : "#FFFFFF");

        yield return ("WindowBgBrush", window);
        yield return ("ChromeBrush", chrome);
        yield return ("SurfaceBrush", Hex(dark ? "#202020" : "#FFFFFF"));
        yield return ("CardBrush", Hex(dark ? "#232323" : "#FFFFFF"));
        yield return ("ElevatedBrush", Hex(dark ? "#2C2C2C" : "#F5F5F5"));
        yield return ("StrokeBrush", Hex(dark ? "#333333" : "#E0E0E0"));
        yield return ("ControlBrush", Hex(dark ? "#3A3A3A" : "#E5E5E5"));
        yield return ("TextBrush", Hex(dark ? "#F3F3F3" : "#1F1F1F"));
        yield return ("TextSecondaryBrush", Hex(dark ? "#D1D5DB" : "#4B5563"));
        yield return ("TextMutedBrush", Hex(dark ? "#9CA3AF" : "#6B7280"));
        yield return ("AccentTextBrush", Hex(dark ? "#60A5FA" : "#1D4ED8"));
        yield return ("AccentChipBrush", Hex(dark ? "#2E384D" : "#DBEAFE"));
    }

    private static Color Hex(string value) => (Color)ColorConverter.ConvertFromString(value);

    private static Color WithAlpha(string value, byte alpha)
    {
        var color = Hex(value);
        return Color.FromArgb(alpha, color.R, color.G, color.B);
    }
}
