using System;
using System.IO;
using System.Diagnostics;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace KeroseneSetup
{
    sealed class Target
    {
        public string Name, Root, Mods, Loader, Exe, Key, Version, Family;
        public string Asi
        {
            get {
                return Path.Combine(Mods, "Kerosene.asi");
            }
        }
        public string Settings
        {
            get {
                return Path.Combine(Mods, @"Kerosene\settings.ini");
            }
        }
        public string Hook
        {
            get {
                return Path.Combine(Mods, "ViceHook.dll");
            }
        }
        public bool Installed
        {
            get {
                return Version != null;
            }
        }

        public Target(string name, string root, string exe, string loader, string key)
        {
            Name = name;
            Root = Files.Full(root);
            Mods = Files.Under(Root, "mods");
            Files.NoLinks(Mods);
            Exe = exe;
            Loader = loader == null ? null : Files.Under(Root, loader);
            Key = key;
            Family = key == "F6" || key == "F7" ? "victory-darner" : "larp";
            Refresh();
        }

        public void Refresh()
        {
            Version = null;
            if (!File.Exists(Asi))
                return;
            var bytes = Files.Read(Asi, 64 * 1024 * 1024);
            var tag = Regex.Match(Encoding.ASCII.GetString(bytes), @"KEROSENE-VERSION:([0-9A-Za-z.+-]+):");
            string value = tag.Success ? tag.Groups[1].Value
                                       : Files.Text(Path.Combine(Mods, @"Kerosene\version.txt")).Trim();
            Version = Release.Valid(value) ? value : "unknown";
        }

        public void CheckClosed()
        {
            if (Exe != null)
                Files.Require(File.Exists(Exe), "Emulator moved. Scan again: " + Name);
            string[] processes = Exe == null
                                     ? (Name == "Darner"   ? new[] { "darner" }
                                        : Name == "MiniXS" ? new[] { "MiniXS" }
                                                           : new[] { "victory", "foxhound", "oceandrive" })
                                     : new[] { Path.GetFileNameWithoutExtension(Exe) };
            foreach (string name in processes)
                foreach (var p in Process.GetProcessesByName(name))
                    using (p)
                    {
                        throw new IOException("Close " + name + " and try again. Setup won't stop it for you.");
                    }
            foreach (string path in new[] { Asi, Hook, Loader })
                if (path != null && File.Exists(path))
                {
                    Files.NoLinks(path);
                    try
                    {
                        using (File.Open(path, FileMode.Open, FileAccess.Read, FileShare.None))
                        {
                        }
                    }
                    catch (IOException)
                    {
                        throw new IOException("In use. Close the game and try again:\n" + path);
                    }
                }
        }
    }

    sealed class Discovery
    {
        readonly string local;
        public string Home
        {
            get {
                return Path.Combine(local, @"Kerosene\Setup");
            }
        }
        public Discovery(string localData)
        {
            local = Files.Full(localData);
        }

        string Darner()
        {
            var env = Environment.GetEnvironmentVariable("DARNER_HOME");
            if (!String.IsNullOrWhiteSpace(env))
                return Files.Full(env.Trim('"'));
            string root = Path.Combine(local, "darner");
            foreach (var l in Files.Text(Path.Combine(root, "folders.txt")).Split('\n'))
                if (l.StartsWith("DARNER_HOME=", StringComparison.OrdinalIgnoreCase))
                    return Files.Full(l.Substring(12).Trim().Trim('"'));
            return root;
        }

        static string MatchExe(string root, string name)
        {
            if (!Directory.Exists(root))
                return null;
            return Directory.EnumerateFiles(root, name).OrderBy(s => s.Length).FirstOrDefault();
        }

        static bool StartsWith(string root, string file, string start)
        {
            string path = Path.Combine(root, file);
            if (!File.Exists(path))
                return false;
            Files.NoLinks(path);
            using (var reader = File.OpenText(path)) return (reader.ReadLine() ?? "")
                .StartsWith(start, StringComparison.OrdinalIgnoreCase);
        }

        public Target Identify(string input)
        {
            var root = Files.Full(input);
            if (File.Exists(root))
                root = Path.GetDirectoryName(root);
            if (!Directory.Exists(root) || root.Length <= 3)
                return null;
            if (Files.CI.Equals(Path.GetFileName(root), "mods"))
                root = Path.GetDirectoryName(root);
            if (Files.CI.Equals(Path.GetFileName(root), "bin") && MatchExe(root, "larp*.exe") != null &&
                !File.Exists(Path.Combine(root, "vodka-launcher.exe")))
                root = Path.GetDirectoryName(root);
            if (root == null || root.Length <= 3)
                return null;
            Files.NoLinks(root);
            string exe;
            if (Files.CI.Equals(root, Path.Combine(local, "victory")) ||
                MatchExe(root, "victory*.exe") != null || MatchExe(root, "foxhound*.exe") != null ||
                MatchExe(root, "oceandrive*.exe") != null)
                return new Target("VIctory / foxhound / Ocean Drive", Path.Combine(local, "victory"), null,
                                  null, "F7");
            if (Files.CI.Equals(root, Path.Combine(local, "darner")) || MatchExe(root, "darner*.exe") != null ||
                File.Exists(Path.Combine(root, "darner-settings.txt")))
                return new Target("Darner", Darner(), null, null, "F6");
            if (File.Exists(Path.Combine(root, "MiniXS.exe")) ||
                (Files.CI.Equals(root, Path.Combine(local, "larp")) &&
                 Directory.Exists(Path.Combine(root, "mods"))))
                return new Target("MiniXS", Path.Combine(local, "larp"), null, null, "F4");
            if (MatchExe(Path.Combine(root, "runtime", "bin"), "larp*.exe") != null)
                root = Path.Combine(root, "runtime");
            exe = MatchExe(Path.Combine(root, "bin"), "larp*.exe");
            if (exe != null)
            {
                bool nerr = File.Exists(Path.Combine(Path.GetDirectoryName(root), "Nerr Launcher.exe")) ||
                            Files.CI.Equals(Path.GetFileName(root), "runtime");
                bool native = StartsWith(root, "BUILD.txt", "larp-more-better") ||
                              StartsWith(root, "README.md", "# larp-more-better");
                return new Target(nerr     ? "Nerr"
                                  : native ? "LARP-More-Better"
                                           : "LARP",
                                  root, exe, native ? null : @"bin\xinput1_4.dll", nerr ? "F5" : "F4");
            }
            if (File.Exists(Path.Combine(root, @"bin\vodka.exe")))
                root = Path.Combine(root, "bin");
            exe = MatchExe(root, "vodka.exe") ??
                  (File.Exists(Path.Combine(root, "vodka-launcher.exe")) ? MatchExe(root, "larp.exe") : null);
            if (exe != null)
                return new Target(StartsWith(root, "README.md", "# vodka-rdna") ? "VODKA-RDNA" : "VODKA", root,
                                  exe, "xinput1_4.dll", "F4");
            if (Directory.Exists(Path.Combine(root, "engine")))
                exe = MatchExe(Path.Combine(root, "engine"), "shadder*-engine.exe");
            if (exe == null)
                exe = MatchExe(root, "shadder*-engine.exe");
            if (exe != null)
                return new Target("SHADDER", Path.GetDirectoryName(exe), exe, null, "F4");
            exe = MatchExe(Path.Combine(root, "target", "release"), "bandaid*.exe") ??
                  MatchExe(root, "bandaid*.exe");
            if (exe == null && File.Exists(Path.Combine(root, ".larp-root")))
                exe = MatchExe(Path.Combine(root, "target", "release"), "larp*.exe");
            if (exe != null)
                return new Target("bandaid / LARP source", Path.GetDirectoryName(exe), exe, "xinput1_4.dll",
                                  "F4");
            return null;
        }

        public List<Target> Find()
        {
            var found = new List<Target>();
            var seen = new HashSet<string>(Files.CI);
            Action<string> add = p =>
            {
                if (String.IsNullOrWhiteSpace(p) || !seen.Add(p))
                    return;
                try
                {
                    var t = Identify(p);
                    if (t != null && !found.Any(o => Files.CI.Equals(o.Mods, t.Mods)))
                        found.Add(t);
                }
                catch (Exception)
                { /* Unavailable locations can be retried manually. */
                }
            };
            foreach (string name in new[] { "VODKA", "vodka-rdna", "larp", "victory", "darner", "MiniXS" })
                add(Path.Combine(local, name));
            try
            {
                add(Darner());
            }
            catch (Exception)
            {
            }
            var shared = Path.Combine(local, "Kerosene");
            foreach (var file in new[] { "installs.txt", "installer-larp-folder.txt",
                                         "installer-vodka-folder.txt", "installer-vodka-rdna-folder.txt" })
            {
                try
                {
                    foreach (string l in Files.Text(Path.Combine(shared, file)).Split('\n').Take(128))
                    {
                        var parts = l.Trim().Split('|');
                        add(parts.Last().Trim('"'));
                        if (parts.Length == 4)
                            add(parts[2]);
                    }
                }
                catch (Exception)
                {
                }
            }
            foreach (string app in new[] { "app.skuza.vodka", "app.vglalala.vodka-rdna" })
            {
                try
                {
                    string json = Files.Text(
                        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), app,
                                     "launcher-config.json"));
                    var config = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(json);
                    add((string)((Dictionary<string, object>)config["paths"])["larpExe"]);
                }
                catch (Exception)
                {
                }
            }
            var roots = new List<string>();
            foreach (var d in DriveInfo.GetDrives())
            {
                if (d.DriveType != DriveType.Fixed || !d.IsReady)
                    continue;
                foreach (var n in new[] { "Games", "ModTesting", "Emulators", "XboxGames", "LARP", "VODKA",
                                          "Nerr-Windows-x64", "SHADDER" })
                    roots.Add(Path.Combine(d.Name, n));
            }
            foreach (var n in new[] { "Desktop", "Downloads", "Games", "Documents" })
                roots.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), n));
            foreach (var r in roots)
            {
                try
                {
                    if (!Directory.Exists(r))
                        continue;
                    Files.NoLinks(r);
                    add(r);
                    foreach (
                        var child in Directory.EnumerateDirectories(r)
                            .Where(
                                s => Regex.IsMatch(
                                    Path.GetFileName(s),
                                    "larp|vodka|nerr|shadder|bandaid|gimzzy|MiniXS|victory|darner|foxhound|ocean.?drive",
                                    RegexOptions.IgnoreCase))
                            .Take(64))
                        add(child);
                }
                catch (Exception)
                {
                }
            }
            return found;
        }
    }
}
