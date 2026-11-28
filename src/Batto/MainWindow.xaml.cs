using System.Windows;
using System.Windows.Interop;
using Batto.Models;
using Batto.Native;
using Batto.Theming;
using Batto.ViewModels;

namespace Batto;

public partial class MainWindow : Window
{
    private readonly MainViewModel _viewModel;

    public MainWindow(MainViewModel viewModel)
    {
        InitializeComponent();
        _viewModel = viewModel;
        DataContext = _viewModel;

        Loaded += OnWindowLoaded;
        Closed += OnWindowClosed;
        ThemeManager.Changed += ApplyWindowAppearance;
    }

    private void OnWindowLoaded(object sender, RoutedEventArgs e)
    {
        ApplyWindowAppearance();
    }

    private void OnWindowClosed(object? sender, EventArgs e)
    {
        ThemeManager.Changed -= ApplyWindowAppearance;
    }

    /// <summary>Title bar colour and, when enabled, the Mica backdrop. Runs at load and on every theme change.</summary>
    private void ApplyWindowAppearance()
    {
        try
        {
            var hwnd = new WindowInteropHelper(this).Handle;
            if (hwnd == IntPtr.Zero) return;

            // DWMWA_USE_IMMERSIVE_DARK_MODE = 20
            int darkMode = ThemeManager.IsDarkActive ? 1 : 0;
            NativeMethods.DwmSetWindowAttribute(hwnd, 20, ref darkMode, sizeof(int));

            if (ThemeManager.MicaActive)
            {
                // DWMWA_SYSTEMBACKDROP_TYPE = 38, DWMSBT_TRANSIENTWINDOW (acrylic) = 3.
                // Acrylic blurs what is behind the window; Mica (2) only tints the wallpaper, so it looked opaque.
                int backdrop = 3;
                NativeMethods.DwmSetWindowAttribute(hwnd, 38, ref backdrop, sizeof(int));

                // Extending the frame over the whole client area lets the backdrop show through.
                var margins = new NativeMethods.MARGINS { Left = -1, Right = -1, Top = -1, Bottom = -1 };
                NativeMethods.DwmExtendFrameIntoClientArea(hwnd, ref margins);
            }
            else
            {
                // DWMSBT_NONE = 1 turns the backdrop off again.
                int backdrop = 1;
                NativeMethods.DwmSetWindowAttribute(hwnd, 38, ref backdrop, sizeof(int));
                var margins = new NativeMethods.MARGINS();
                NativeMethods.DwmExtendFrameIntoClientArea(hwnd, ref margins);
            }

            if (PresentationSource.FromVisual(this) is HwndSource source)
            {
                // Area not covered by WPF content shows the backdrop instead of a solid colour.
                source.CompositionTarget.BackgroundColor = ThemeManager.MicaActive
                    ? System.Windows.Media.Colors.Transparent
                    : (ThemeManager.IsDarkActive
                        ? System.Windows.Media.Color.FromRgb(0x18, 0x18, 0x18)
                        : System.Windows.Media.Color.FromRgb(0xF3, 0xF3, 0xF3));
            }
        }
        catch
        {
        }
    }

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
