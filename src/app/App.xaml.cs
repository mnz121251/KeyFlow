using System.Windows;

namespace KeyFlow.Settings;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        var settings = AppSettings.Load();
        ThemeManager.Apply(settings.Theme, settings.AccentColor, this);
    }
}
