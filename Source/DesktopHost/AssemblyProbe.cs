using System.Reflection;
using System.Runtime.Loader;

namespace War3DeathSettlement.Desktop;

/// <summary>
/// WebView2 的 NuGet 包程序集放在 <c>Desktop\webview2\</c> 子目录，不在应用根目录。
///
/// 宿主的 TPA 解析对 NuGet 包资产只按文件名到应用目录查找，<c>deps.json</c> 里的子目录
/// 前缀会被忽略，所以默认加载一定失败；这里在默认加载上下文解析失败时从子目录补加载。
/// </summary>
internal static class AssemblyProbe
{
    private const string FolderName = "webview2";
    private const string PackagePrefix = "Microsoft.Web.WebView2.";

    private static bool _registered;

    internal static void Ensure()
    {
        if (_registered) return;
        _registered = true;

        string dir = Path.Combine(AppContext.BaseDirectory, FolderName);
        if (!Directory.Exists(dir)) return;

        AssemblyLoadContext.Default.Resolving += (context, name) =>
        {
            string? simpleName = name.Name;
            if (simpleName is null ||
                !simpleName.StartsWith(PackagePrefix, StringComparison.Ordinal))
            {
                return null;
            }

            string path = Path.Combine(dir, simpleName + ".dll");
            return File.Exists(path) ? context.LoadFromAssemblyPath(path) : null;
        };
    }
}
