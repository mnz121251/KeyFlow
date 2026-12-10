using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace KeyFlow.Settings;

// Theme handling for the WPF settings app. Light / dark / follow-system,
// plus the user-chosen accent colour (hex string, e.g. "#0F766E").
// The accent is parsed defensively: an invalid hex falls back to Teal.
public static class ThemeManager
{
    public static readonly Dictionary<string, string> Accents = new()
    {
        ["Teal"] = "#0F766E",
        ["Green"] = "#15803D",
        ["Blue"] = "#1D4ED8",
        ["Purple"] = "#7E22CE",
        ["Orange"] = "#C2410C",
    };

    public const string DefaultAccentHex = "#0F766E";

    public static System.Windows.Media.Color ParseAccent(string? accentHex)
    {
        try
        {
            if (!string.IsNullOrWhiteSpace(accentHex))
            {
                var hex = accentHex.TrimStart('#');
                if (hex.Length == 6
                    && byte.TryParse(hex.Substring(0, 2), System.Globalization.NumberStyles.HexNumber, null, out var r)
                    && byte.TryParse(hex.Substring(2, 2), System.Globalization.NumberStyles.HexNumber, null, out var g)
                    && byte.TryParse(hex.Substring(4, 2), System.Globalization.NumberStyles.HexNumber, null, out var b))
                {
                    return System.Windows.Media.Color.FromRgb(r, g, b);
                }
            }
        }
        catch
        {
            // Fall through to the default.
        }
        return System.Windows.Media.Color.FromRgb(0x0F, 0x76, 0x6E);
    }

    // Font families the settings app offers. Nirmala UI and
    // SolaimanLipi render Bengali; Segoe UI is the Windows default.
    // A name not installed on the PC falls back to Segoe UI — WPF
    // does that automatically for an unknown family name.
    public static readonly string[] FontFamilies =
        { "Segoe UI", "Nirmala UI", "SolaimanLipi", "Kalpurush", "Arial" };

    // Milestone 5: custom accent as a free hex value, validated the
    // same way as ParseAccent. Returns the effective hex (the
    // custom value when it parses, otherwise the preset).
    public static string EffectiveAccent(string? customHex, string presetHex)
    {
        if (string.IsNullOrWhiteSpace(customHex)) return presetHex;
        var hex = customHex.Trim().TrimStart('#');
        if (hex.Length == 6 &&
            byte.TryParse(hex.Substring(0, 2), System.Globalization.NumberStyles.HexNumber, null, out _) &&
            byte.TryParse(hex.Substring(2, 2), System.Globalization.NumberStyles.HexNumber, null, out _) &&
            byte.TryParse(hex.Substring(4, 2), System.Globalization.NumberStyles.HexNumber, null, out _))
            return "#" + hex.ToUpperInvariant();
        return presetHex;
    }

    public static void Apply(string theme, string accentHex, System.Windows.Application app)
    {
        var dict = new System.Windows.ResourceDictionary();
        var accent = ParseAccent(accentHex);
        switch ((theme ?? "system").ToLowerInvariant())
        {
            case "dark":
                dict["KeyFlowBackground"] = System.Windows.Media.Color.FromRgb(0x1E, 0x1E, 0x1E);
                dict["KeyFlowForeground"] = System.Windows.Media.Color.FromRgb(0xF2, 0xF2, 0xF2);
                break;
            case "light":
            default: // "light" and "system" — system theme is read by the
                     // OS at startup; light is the safe default here.
                dict["KeyFlowBackground"] = System.Windows.Media.Color.FromRgb(0xFF, 0xFF, 0xFF);
                dict["KeyFlowForeground"] = System.Windows.Media.Color.FromRgb(0x1A, 0x1A, 0x1A);
                break;
        }
        dict["KeyFlowAccent"] = accent;
        app.Resources.MergedDictionaries.Clear();
        app.Resources.MergedDictionaries.Add(dict);
    }
}
