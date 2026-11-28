using System.Windows;
using System.Windows.Interop;
using System.Windows.Shell;
using Batto.Models;
using Batto.Native;
using Batto.Theming;
using Batto.ViewModels;

namespace Batto;

public partial class MainWindow : Window
{
    private const double CaptionHeight = 32;

    private readonly MainViewModel _viewModel;

    /// <summary>
    /// Whether this window was built as a layered (transparent) window. WPF only accepts
    /// AllowsTransparency before the window is shown, so a change of mode needs a new window.
    /// </summary>
    private readonly bool _isTransparentWindow;

    /// <summary>Raised when the transparency mode changed and this window must be replaced by a new one.</summary>
    public event Action? RebuildRequested;

    public MainWindow(MainViewModel viewModel)
    {
        InitializeComponent();
        _viewModel = viewModel;
        DataContext = _viewModel;

        _isTransparentWindow = ThemeManager.TransparentActive;
        if (_isTransparentWindow)
        {
            ConfigureTransparentWindow();
        }

        Loaded += OnWindowLoaded;
        Closed += OnWindowClosed;
        ThemeManager.Changed += OnThemeChanged;
    }

    public bool IsSettingsTabSelected => TabSettingsRadio.IsChecked == true;

    public void SelectSettingsTab() => TabSettingsRadio.IsChecked = true;

    /// <summary>
    /// A layered window has no system title bar, so the window draws its own and WindowChrome
    /// keeps dragging and resizing working.
    /// </summary>
    private void ConfigureTransparentWindow()
    {
        WindowStyle = WindowStyle.None;
        AllowsTransparency = true;

        WindowChrome.SetWindowChrome(this, new WindowChrome
        {
            CaptionHeight = CaptionHeight,
            ResizeBorderThickness = new Thickness(6),
            GlassFrameThickness = new Thickness(0),
            CornerRadius = new CornerRadius(0),
            UseAeroCaptionButtons = false
        });

        CustomTitleBar.Visibility = Visibility.Visible;
        WindowOutline.BorderThickness = new Thickness(1);
        StateChanged += OnWindowStateChanged;
    }

    private void OnWindowLoaded(object sender, RoutedEventArgs e)
    {
        ApplyWindowAppearance();
    }

    private void OnWindowClosed(object? sender, EventArgs e)
    {
        ThemeManager.Changed -= OnThemeChanged;
    }

    private void OnThemeChanged()
    {
        if (ThemeManager.TransparentActive != _isTransparentWindow)
        {
            // Let the current event finish before the window is replaced.
            Dispatcher.BeginInvoke(() => RebuildRequested?.Invoke());
            return;
        }

        ApplyWindowAppearance();
    }

    /// <summary>Colours the system title bar to match the theme. A transparent window draws its own bar instead.</summary>
    private void ApplyWindowAppearance()
    {
        if (_isTransparentWindow) return;

        try
        {
            var hwnd = new WindowInteropHelper(this).Handle;
            if (hwnd == IntPtr.Zero) return;

            // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
            int darkMode = ThemeManager.IsDarkActive ? 1 : 0;
            NativeMethods.DwmSetWindowAttribute(hwnd, 20, ref darkMode, sizeof(int));
        }
        catch
        {
        }
    }

    private void OnWindowStateChanged(object? sender, EventArgs e)
    {
        bool maximized = WindowState == WindowState.Maximized;

        // Without a system frame, a maximized window would cover the taskbar and spill past the screen edge.
        if (maximized)
        {
            MaxHeight = SystemParameters.WorkArea.Height + 14;
            MaxWidth = SystemParameters.WorkArea.Width + 14;
        }

        WindowOutline.Padding = maximized ? new Thickness(7) : new Thickness(0);
        MaximizeButton.Content = maximized ? "" : "";
        MaximizeButton.ToolTip = maximized ? "Restaurar" : "Maximizar";
    }

    private void OnCaptionMinimizeClicked(object sender, RoutedEventArgs e) => WindowState = WindowState.Minimized;

    private void OnCaptionMaximizeClicked(object sender, RoutedEventArgs e) =>
        WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;

    private void OnCaptionCloseClicked(object sender, RoutedEventArgs e) => Close();

    // Closing does not exit the app (ShutdownMode is OnExplicitShutdown): the tray keeps running and
    // App builds a new window on the next open. Destroying it frees the visual tree while only the tray is used.
    private void OnMinimizeToTrayClicked(object sender, RoutedEventArgs e)
    {
        Close();
    }

    private void OnTrayVisibilityToggled(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: BluetoothDeviceModel device })
        {
            _viewModel.ToggleDeviceTray(device);
        }
    }

    private void OnDeviceTypeChanged(object sender, System.Windows.Controls.SelectionChangedEventArgs e)
    {
        if (sender is System.Windows.Controls.ComboBox { DataContext: BluetoothDeviceModel device, SelectedValue: DeviceType type }
            && device.Type != type)
        {
            _viewModel.ChangeDeviceType(device, type);
        }
    }

    private void OnPriorityUpClicked(object sender, RoutedEventArgs e) => ChangePriority(sender, +1);

    private void OnPriorityDownClicked(object sender, RoutedEventArgs e) => ChangePriority(sender, -1);

    private void ChangePriority(object sender, int delta)
    {
        if (sender is FrameworkElement { DataContext: BluetoothDeviceModel device })
        {
            _viewModel.ChangeDevicePriority(device, delta);
        }
    }
}
