using Avalonia;
using Avalonia.Headless;
using System.Collections.Concurrent;

namespace Batto.Linux.Tests;

/// <summary>
/// Runs UI work on one dedicated thread that owns the headless Avalonia app. Avalonia objects belong to
/// the thread that created the application, and xunit runs each test on a different thread.
/// </summary>
internal static class HeadlessAvalonia
{
    private static readonly BlockingCollection<(Action Work, TaskCompletionSource Done)> Queue = new();
    private static readonly object Gate = new();
    private static bool _started;

    public static void Run(Action work)
    {
        EnsureStarted();
        var done = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Queue.Add((work, done));
        done.Task.GetAwaiter().GetResult();
    }

    private static void EnsureStarted()
    {
        lock (Gate)
        {
            if (_started) return;
            var ready = new TaskCompletionSource();
            var thread = new Thread(() => Loop(ready)) { IsBackground = true, Name = "headless-avalonia-ui" };
            thread.Start();
            ready.Task.GetAwaiter().GetResult();
            _started = true;
        }
    }

    private static void Loop(TaskCompletionSource ready)
    {
        try
        {
            AppBuilder.Configure<App>()
                .UseSkia()
                .UseHeadless(new AvaloniaHeadlessPlatformOptions { UseHeadlessDrawing = false })
                .SetupWithoutStarting();
            ready.SetResult();
        }
        catch (Exception ex)
        {
            ready.SetException(ex);
            return;
        }

        foreach (var (work, done) in Queue.GetConsumingEnumerable())
        {
            try
            {
                work();
                done.SetResult();
            }
            catch (Exception ex)
            {
                done.SetException(ex);
            }
        }
    }
}
