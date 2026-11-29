using Avalonia;
using Avalonia.Media;
using Avalonia.Platform;
using Avalonia.Styling;
using Avalonia.Threading;
using Batto.Models;

namespace Batto.Linux.Theming;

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
    public const int MaxSurfaceTransparency = ThemePalette.MaxSurfaceTransparency;

    private const string TextShadowKey = "TopTextShadow";
    private const double TextShadowBlur = 3;

    private static AppSettings? _settings;
    private static IPlatformSettings? _subscribedTo;

    /// <summary>Raised after the theme is applied, so windows can be rebuilt when the transparency mode changed.</summary>
    public static event Action? Changed;

    public static bool IsDarkActive { get; private set; } = true;

    /// <summary>
    /// True when the main window should be built see-through. The window hints and decorations are read
    /// when the window is shown, so the window is rebuilt when this changes.
    /// </summary>
    public static bool TransparentActive { get; private set; }

    public static void Initialize(AppSettings settings)
    {
        _settings = settings;
        SubscribeToSystemTheme();
        Apply();
    }

    public static void Apply()
    {
        var app = Application.Current;
        if (_settings == null || app == null) return;

        IsDarkActive = ResolveIsDark(_settings.Theme, app.PlatformSettings);
        TransparentActive = _settings.UseWindowsTransparency;

        // The built-in controls (combo box, switch, slider) follow the same variant as the palette.
        app.RequestedThemeVariant = IsDarkActive ? ThemeVariant.Dark : ThemeVariant.Light;

        foreach (var (key, color) in ThemePalette.Build(IsDarkActive, TransparentActive, _settings.SurfaceTransparency))
        {
            app.Resources[key] = new SolidColorBrush(color).ToImmutable();
        }

        // Text on the top bars sits on the see-through background, so it gets a soft glow in the opposite
        // colour to stay readable over any wallpaper. The glow is off on the opaque window.
        app.Resources[TextShadowKey] = new DropShadowEffect
        {
            Color = IsDarkActive ? Colors.Black : Colors.White,
            OffsetX = 0,
            OffsetY = 0,
            BlurRadius = TextShadowBlur,
            Opacity = TransparentActive ? 1 : 0
        };

        Changed?.Invoke();
    }

    public static bool ResolveIsDark(string theme, IPlatformSettings? platform)
    {
        return theme switch
        {
            LightTheme => false,
            DarkTheme => true,
            _ => !IsSystemLight(platform)
        };
    }

    private static bool IsSystemLight(IPlatformSettings? platform) =>
        platform?.GetColorValues().ThemeVariant == PlatformThemeVariant.Light;

    private static void SubscribeToSystemTheme()
    {
        var platform = Application.Current?.PlatformSettings;
        if (platform == null || ReferenceEquals(platform, _subscribedTo)) return;

        platform.ColorValuesChanged += OnSystemColorsChanged;
        _subscribedTo = platform;
    }

    private static void OnSystemColorsChanged(object? sender, PlatformColorValues e)
    {
        if (_settings?.Theme != SystemTheme) return;

        Dispatcher.UIThread.Post(Apply);
    }
}
