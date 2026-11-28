using System.Windows;
using System.Windows.Media;
using Batto.Models;
using Microsoft.Win32;

namespace Batto.Theming;

/// <summary>
/// Applies the light/dark theme and the optional Windows 11 Mica backdrop.
/// The XAML refers to brushes by key (DynamicResource); this class replaces those entries
/// so every open window updates at once.
/// </summary>
public static class ThemeManager
{
    public const string SystemTheme = "System";
    public const string LightTheme = "Light";
    public const string DarkTheme = "Dark";

    // Windows 11 build that introduced the DWM system backdrop attribute (Mica/Acrylic).
    private const int MinBuildForMica = 22621;

    private static AppSettings? _settings;
    private static bool _subscribed;

    /// <summary>Raised after the theme is applied, so windows can update their title bar and backdrop.</summary>
    public static event Action? Changed;

    public static bool IsDarkActive { get; private set; } = true;

    /// <summary>True when the Mica backdrop is in use right now.</summary>
    public static bool MicaActive { get; private set; }

    public static bool MicaSupported => Environment.OSVersion.Version.Build >= MinBuildForMica;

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
        MicaActive = _settings.UseWindowsTransparency && MicaSupported;

        var resources = Application.Current.Resources;
        foreach (var (key, color) in BuildPalette(IsDarkActive, MicaActive, _settings.SurfaceTransparency))
        {
            var brush = new SolidColorBrush(color);
            brush.Freeze();
            resources[key] = brush;
        }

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

    /// <summary>Clamps the user's percentage so the surfaces never become fully invisible.</summary>
    public const int MaxSurfaceTransparency = 60;

    private static IEnumerable<(string Key, Color Color)> BuildPalette(bool dark, bool mica, int transparencyPercent)
    {
        // The window itself is see-through only when Mica is on; the cards and header use the user's level.
        int percent = Math.Clamp(transparencyPercent, 0, MaxSurfaceTransparency);
        byte alpha = (byte)Math.Round(255 * (100 - percent) / 100.0);

        Color window = mica ? Colors.Transparent : Hex(dark ? "#181818" : "#F3F3F3");
        Color surface = WithAlpha(dark ? "#202020" : "#FFFFFF", alpha);
        Color card = WithAlpha(dark ? "#232323" : "#FFFFFF", alpha);
        Color elevated = WithAlpha(dark ? "#2C2C2C" : "#F5F5F5", alpha);

        yield return ("WindowBgBrush", window);
        yield return ("SurfaceBrush", surface);
        yield return ("CardBrush", card);
        yield return ("ElevatedBrush", elevated);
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
