using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Media;
using Avalonia.VisualTree;
using Batto.Linux.Theming;
using Batto.Linux.UI;
using Batto.Models;
using Xunit;

namespace Batto.Linux.Tests;

public class ThemePaletteTests
{
    private static Color Find(IReadOnlyList<(string Key, Color Color)> palette, string key) =>
        palette.First(entry => entry.Key == key).Color;

    [Fact]
    public void OpaqueWindow_KeepsFullAlpha()
    {
        var palette = ThemePalette.Build(dark: true, transparent: false, transparencyPercent: 80);

        Assert.Equal(255, Find(palette, ThemePalette.WindowBackgroundKey).A);
        Assert.Equal(255, Find(palette, ThemePalette.ChromeKey).A);
    }

    [Theory]
    [InlineData(0, 255)]
    [InlineData(30, 178)]
    [InlineData(50, 128)]
    public void TransparentWindow_AlphaFollowsTheLevel(int percent, int expectedAlpha)
    {
        var palette = ThemePalette.Build(dark: true, transparent: true, transparencyPercent: percent);

        Assert.Equal(expectedAlpha, Find(palette, ThemePalette.WindowBackgroundKey).A);
        Assert.Equal(expectedAlpha, Find(palette, ThemePalette.ChromeKey).A);
    }

    [Theory]
    [InlineData(100)]
    [InlineData(250)]
    public void TransparentWindow_NeverReachesZeroAlpha(int percent)
    {
        // A fully transparent pixel lets clicks fall through to the window behind.
        Assert.Equal(1, ThemePalette.BackgroundAlpha(percent));
    }

    [Fact]
    public void NegativeLevel_IsTreatedAsOpaque()
    {
        Assert.Equal(255, ThemePalette.BackgroundAlpha(-20));
    }

    [Fact]
    public void CardsStayOpaqueWhenTransparent()
    {
        var palette = ThemePalette.Build(dark: false, transparent: true, transparencyPercent: 100);

        Assert.Equal(255, Find(palette, "CardBrush").A);
        Assert.Equal(255, Find(palette, "TextBrush").A);
    }

    [Fact]
    public void LightAndDarkDifferInTextAndBackground()
    {
        var dark = ThemePalette.Build(true, false, 0);
        var light = ThemePalette.Build(false, false, 0);

        Assert.NotEqual(Find(dark, "TextBrush"), Find(light, "TextBrush"));
        Assert.NotEqual(Find(dark, ThemePalette.WindowBackgroundKey), Find(light, ThemePalette.WindowBackgroundKey));
    }

    [Theory]
    [InlineData(ThemeManager.LightTheme, false)]
    [InlineData(ThemeManager.DarkTheme, true)]
    [InlineData(ThemeManager.SystemTheme, true)]
    public void ResolveIsDark_ForcedThemesIgnoreTheSystem_AndSystemDefaultsToDark(string theme, bool expectedDark)
    {
        Assert.Equal(expectedDark, ThemeManager.ResolveIsDark(theme, platform: null));
    }
}

public class ThemeFlowTests
{
    private sealed class Actions : IDeviceActions
    {
        public int Saves { get; private set; }
        public void SetTrayVisibility(BluetoothDeviceModel device, bool isVisible) { }
        public void SetPriority(BluetoothDeviceModel device, int priority) { }
        public void SetDeviceType(BluetoothDeviceModel device, DeviceType type) { }
        public void SaveSettings() => Saves++;
        public void RefreshNow() { }
        public void MinimizeToTray() { }
        public void Quit() { }
    }

    private static (MainViewModel ViewModel, AppSettings Settings, Actions Actions) Create()
    {
        var settings = new AppSettings();
        var actions = new Actions();
        var viewModel = new MainViewModel();
        viewModel.Attach(actions, settings);
        ThemeManager.Initialize(settings);
        return (viewModel, settings, actions);
    }

    [Fact]
    public void ChangingTheme_SavesAndAppliesTheBrushes()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, actions) = Create();

            viewModel.SelectedTheme = viewModel.ThemeChoices.First(c => c.Key == ThemeManager.LightTheme);

            Assert.Equal(ThemeManager.LightTheme, settings.Theme);
            Assert.Equal(1, actions.Saves);
            Assert.False(ThemeManager.IsDarkActive);
            var text = (ISolidColorBrush)Application.Current!.Resources["TextBrush"]!;
            Assert.Equal(Color.Parse("#1F1F1F"), text.Color);
        });
    }

    [Fact]
    public void TurningTransparencyOn_SetsTheModeAndLowersTheWindowAlpha()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, _) = Create();
            viewModel.SurfaceTransparency = 50;

            viewModel.UseWindowsTransparency = true;

            Assert.True(settings.UseWindowsTransparency);
            Assert.True(ThemeManager.TransparentActive);
            var window = (ISolidColorBrush)Application.Current!.Resources[ThemePalette.WindowBackgroundKey]!;
            Assert.Equal(128, window.Color.A);
        });
    }

    [Fact]
    public void ChangingTheLevelAlone_KeepsTheModeButUpdatesTheAlpha()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, _, _) = Create();
            viewModel.UseWindowsTransparency = true;
            int modeChanges = 0;
            void OnChanged() { if (!ThemeManager.TransparentActive) modeChanges++; }
            ThemeManager.Changed += OnChanged;

            viewModel.SurfaceTransparency = 80;
            ThemeManager.Changed -= OnChanged;

            Assert.Equal(0, modeChanges);
            var window = (ISolidColorBrush)Application.Current!.Resources[ThemePalette.WindowBackgroundKey]!;
            Assert.Equal(ThemePalette.BackgroundAlpha(80), window.Color.A);
        });
    }

    [Fact]
    public void SurfaceTransparency_IsClamped()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, _) = Create();

            viewModel.SurfaceTransparency = 400;

            Assert.Equal(ThemeManager.MaxSurfaceTransparency, settings.SurfaceTransparency);
        });
    }

    [Fact]
    public void UnknownStoredTheme_ShowsTheSystemChoice()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, _) = Create();
            settings.Theme = "Sepia";

            Assert.Equal(ThemeManager.SystemTheme, viewModel.SelectedTheme.Key);
        });
    }

    [Fact]
    public void TransparentWindow_AsksForARebuildOnlyWhenTheModeChanges()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, _, _) = Create();
            ThemeManager.Apply();
            var window = new UI.MainWindow(viewModel);
            int rebuilds = 0;
            window.RebuildRequested += () => rebuilds++;
            window.Show();

            viewModel.SurfaceTransparency = 40;
            Avalonia.Threading.Dispatcher.UIThread.RunJobs();
            Assert.Equal(0, rebuilds);

            viewModel.UseWindowsTransparency = true;
            Avalonia.Threading.Dispatcher.UIThread.RunJobs();
            Assert.Equal(1, rebuilds);

            window.Close();
            viewModel.UseWindowsTransparency = false;
        });
    }

    [Fact]
    public void TransparentWindow_ShowsItsOwnTitleBarAndResizeGrips()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, _, _) = Create();
            viewModel.UseWindowsTransparency = true;

            var window = new UI.MainWindow(viewModel);
            window.Show();

            Assert.True(window.FindControl<Control>("CustomTitleBar")!.IsVisible);
            Assert.True(window.FindControl<Control>("ResizeGrips")!.IsVisible);
            Assert.Equal(WindowDecorations.None, window.WindowDecorations);
            Assert.Contains(WindowTransparencyLevel.Transparent, window.TransparencyLevelHint);
            window.Close();
            viewModel.UseWindowsTransparency = false;
        });
    }

    [Fact]
    public void OpaqueWindow_KeepsTheSystemFrame()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, _, _) = Create();
            viewModel.UseWindowsTransparency = false;

            var window = new UI.MainWindow(viewModel);
            window.Show();

            Assert.False(window.FindControl<Control>("CustomTitleBar")!.IsVisible);
            Assert.False(window.FindControl<Control>("ResizeGrips")!.IsVisible);
            Assert.Equal(WindowDecorations.Full, window.WindowDecorations);
            window.Close();
        });
    }

    [Fact]
    public void SettingsSlider_WritesBackToTheViewModel()
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, _) = Create();
            viewModel.IsSettingsTab = true;
            var window = new UI.MainWindow(viewModel);
            window.Show();
            Avalonia.Threading.Dispatcher.UIThread.RunJobs();

            var slider = FindSlider(window);
            slider.Value = 65;

            Assert.Equal(65, settings.SurfaceTransparency);
            window.Close();
        });
    }

    private static Slider FindSlider(Window window) =>
        window.GetVisualDescendants().OfType<Slider>()
            .First(s => s.Maximum == 100 && s.GetValue(Slider.TickFrequencyProperty) == 5);

    [Theory]
    [InlineData(ThemeManager.DarkTheme, false, 30, "dark")]
    [InlineData(ThemeManager.LightTheme, false, 30, "light")]
    [InlineData(ThemeManager.DarkTheme, true, 50, "dark-transparent")]
    [InlineData(ThemeManager.LightTheme, true, 50, "light-transparent")]
    public void RenderThemes_WriteScreenshotsForReview(string theme, bool transparent, int level, string name)
    {
        HeadlessAvalonia.Run(() =>
        {
            var (viewModel, settings, _) = Create();
            settings.Theme = theme;
            settings.UseWindowsTransparency = transparent;
            settings.SurfaceTransparency = level;
            ThemeManager.Apply();
            viewModel.Load(
            [
                new BluetoothDeviceModel { Id = "a", Name = "X11mouse2", Type = DeviceType.Mouse, IsConnected = true, BatteryLevel = 76, HasBatteryInfo = true, BatterySource = "BlueZ (Battery1)", LastUpdated = DateTime.Now, IsTrayVisible = true },
                new BluetoothDeviceModel { Id = "b", Name = "AK820", Type = DeviceType.Keyboard, IsConnected = true, BatteryLevel = 19, HasBatteryInfo = true, BatterySource = "BlueZ (Battery1)", LastUpdated = DateTime.Now, IsTrayVisible = true },
            ]);

            var window = new UI.MainWindow(viewModel);
            window.Show();
            Avalonia.Threading.Dispatcher.UIThread.RunJobs();
            window.UpdateLayout();

            var frame = new Avalonia.Media.Imaging.RenderTargetBitmap(new PixelSize((int)window.Width, (int)window.Height));
            frame.Render(window);
            string path = Path.Combine(Path.GetTempPath(), $"batto-linux-theme-{name}.png");
            frame.Save(path, new Avalonia.Media.Imaging.PngBitmapEncoderOptions());
            Assert.True(File.Exists(path));

            window.Close();
            settings.UseWindowsTransparency = false;
            settings.Theme = ThemeManager.SystemTheme;
            ThemeManager.Apply();
        });
    }
}
