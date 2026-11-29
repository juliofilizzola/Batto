using System.Text.Json.Serialization;

namespace Batto.Models;

public class DevicePreference
{
    public bool IsVisibleInTray { get; set; } = true;
    public int Priority { get; set; } = 0;
    public string? CustomDisplayName { get; set; }
    /// <summary>User-chosen icon type; null keeps the type detected from the device name.</summary>
    public DeviceType? TypeOverride { get; set; }
}

public class AppSettings
{
    public int RefreshIntervalSeconds { get; set; } = 60;
    public bool StartWithWindows { get; set; } = false;
    public bool StartMinimized { get; set; } = true;
    public bool NotifyLowBattery { get; set; } = true;
    public bool NotifyCriticalBattery { get; set; } = true;
    public bool NotifyConnected { get; set; } = true;
    public bool NotifyDisconnected { get; set; } = true;
    public int MaxTrayIcons { get; set; } = 6;

    /// <summary>Keep Batto icons promoted out of the Windows 11 overflow (^) menu.</summary>
    public bool PromoteTrayIcons { get; set; } = true;

    /// <summary>"System" follows the system light/dark mode; "Light" or "Dark" forces one.</summary>
    public string Theme { get; set; } = "System";

    /// <summary>Make the main window background see-through, with its own title bar (Windows and Linux).</summary>
    public bool UseWindowsTransparency { get; set; } = false;

    /// <summary>How see-through the window background and the top bars are, in percent (0 = opaque, 100 = most transparent).</summary>
    public int SurfaceTransparency { get; set; } = 30;

    public Dictionary<string, DevicePreference> DevicePreferences { get; set; } = new(StringComparer.OrdinalIgnoreCase);

    public DevicePreference GetPreference(string deviceId)
    {
        if (DevicePreferences.TryGetValue(deviceId, out var pref))
            return pref;

        var newPref = new DevicePreference();
        DevicePreferences[deviceId] = newPref;
        return newPref;
    }
}
