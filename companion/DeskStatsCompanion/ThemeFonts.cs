using System.Drawing.Text;
using System.Reflection;
using System.Runtime.InteropServices;

namespace DeskStatsCompanion;

static class ThemeFonts
{
    static readonly PrivateFontCollection quantico = new();
    static readonly List<IntPtr> fontMemory = [];

    static ThemeFonts()
    {
        try
        {
            var assembly = Assembly.GetExecutingAssembly();
            foreach (string resource in assembly.GetManifestResourceNames()
                         .Where(name => name.EndsWith("Quantico-Regular.ttf", StringComparison.OrdinalIgnoreCase) ||
                                        name.EndsWith("Quantico-Bold.ttf", StringComparison.OrdinalIgnoreCase)))
            {
                using Stream? stream = assembly.GetManifestResourceStream(resource);
                if (stream == null) continue;
                byte[] bytes = new byte[stream.Length];
                stream.ReadExactly(bytes);
                IntPtr memory = Marshal.AllocCoTaskMem(bytes.Length);
                Marshal.Copy(bytes, 0, memory, bytes.Length);
                quantico.AddMemoryFont(memory, bytes.Length);
                fontMemory.Add(memory); // PrivateFontCollection needs the memory for its lifetime.
            }
        }
        catch (Exception e) { Log.Write($"Could not load Quantico: {e.Message}"); }
    }

    public static Font Dashboard(float size, FontStyle style = FontStyle.Regular) =>
        quantico.Families.Length > 0
            ? new Font(quantico.Families[0], size, style, GraphicsUnit.Point)
            : new Font("Cascadia Mono", size, style, GraphicsUnit.Point);

    public static Font Classic(float size, FontStyle style = FontStyle.Regular) =>
        new("Bahnschrift SemiCondensed", size, style, GraphicsUnit.Point);
}
