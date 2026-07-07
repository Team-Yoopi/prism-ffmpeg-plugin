// Registers this package's native plugin folder with Prism's capability
// registry so the FFmpeg decoder is discovered in the editor.
//
// Player builds need no bootstrap: Unity merges every package's native
// plugins into the application's single Plugins directory, which the
// registry's default path already covers.
#if UNITY_EDITOR
using System.IO;
using UnityEditor;
using Prism.Native;

namespace Prism.Ffmpeg.Editor
{
    [InitializeOnLoad]
    internal static class PrismFfmpegBootstrap
    {
        static PrismFfmpegBootstrap()
        {
            var pkg = UnityEditor.PackageManager.PackageInfo.FindForAssembly(
                typeof(PrismFfmpegBootstrap).Assembly);
            if (pkg == null) return;

            string dir = Path.Combine(pkg.resolvedPath, "Plugins", "Windows", "x86_64");
            if (Directory.Exists(dir))
                PrismCapabilityRegistry.RegisterPluginDirectory(dir);
        }
    }
}
#endif
