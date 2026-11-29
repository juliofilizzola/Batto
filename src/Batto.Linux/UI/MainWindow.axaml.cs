using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;
using Batto.Linux.Theming;

namespace Batto.Linux.UI;

/// <summary>Main window. All state and behaviour live in <see cref="MainViewModel"/>; this class only hosts the view.</summary>
public partial class MainWindow : Window
{
    private const string MaximizeGlyph = "□";
    private const string RestoreGlyph = "❐";
    private const string MaximizeTip = "Maximizar";
    private const string RestoreTip = "Restaurar";

    /// <summary>
    /// Whether this window was built see-through. Decorations and the transparency hint are read when the
    /// window is shown, so a change of mode needs a new window.
    /// </summary>
    private readonly bool _isTransparentWindow;

    /// <summary>Parameterless constructor for the XAML loader; the app always uses the view model overload.</summary>
    public MainWindow() : this(new MainViewModel())
    {
    }

    public MainWindow(MainViewModel viewModel)
    {
        InitializeComponent();
        DataContext = viewModel;
        TitleText.Text = Title;

        _isTransparentWindow = ThemeManager.TransparentActive;
        if (_isTransparentWindow)
        {
            ConfigureTransparentWindow();
        }

        ThemeManager.Changed += OnThemeChanged;
        Closed += OnWindowClosed;
    }

    /// <summary>Raised when the transparency mode changed and this window must be replaced by a new one.</summary>
    public event Action? RebuildRequested;

    /// <summary>
    /// A see-through window has no system title bar, so the window draws its own and the strips along the
    /// edges take over resizing.
    /// </summary>
    private void ConfigureTransparentWindow()
    {
        WindowDecorations = WindowDecorations.None;
        TransparencyLevelHint = [WindowTransparencyLevel.Transparent];

        CustomTitleBar.IsVisible = true;
        ResizeGrips.IsVisible = true;
        WindowOutline.BorderThickness = new Thickness(1);
    }

    private void OnWindowClosed(object? sender, EventArgs e) => ThemeManager.Changed -= OnThemeChanged;

    private void OnThemeChanged()
    {
        if (ThemeManager.TransparentActive == _isTransparentWindow) return;

        // Let the current event finish before the window is replaced.
        Dispatcher.UIThread.Post(() => RebuildRequested?.Invoke());
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == WindowStateProperty) UpdateMaximizeButton();
    }

    private void UpdateMaximizeButton()
    {
        bool maximized = WindowState == WindowState.Maximized;
        MaximizeButton.Content = maximized ? RestoreGlyph : MaximizeGlyph;
        ToolTip.SetTip(MaximizeButton, maximized ? RestoreTip : MaximizeTip);
    }

    private void OnTitleBarPressed(object? sender, PointerPressedEventArgs e)
    {
        if (e.GetCurrentPoint(this).Properties.IsLeftButtonPressed) BeginMoveDrag(e);
    }

    private void OnTitleBarDoubleTapped(object? sender, TappedEventArgs e) => ToggleMaximize();

    private void OnResizeGripPressed(object? sender, PointerPressedEventArgs e)
    {
        if (sender is not Control { Tag: string edgeName }) return;
        if (!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed) return;
        if (!Enum.TryParse(edgeName, out WindowEdge edge)) return;

        BeginResizeDrag(edge, e);
    }

    private void OnCaptionMinimizeClicked(object? sender, Avalonia.Interactivity.RoutedEventArgs e) =>
        WindowState = WindowState.Minimized;

    private void OnCaptionMaximizeClicked(object? sender, Avalonia.Interactivity.RoutedEventArgs e) => ToggleMaximize();

    private void OnCaptionCloseClicked(object? sender, Avalonia.Interactivity.RoutedEventArgs e) => Close();

    private void ToggleMaximize() =>
        WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
}
