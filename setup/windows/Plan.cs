using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;

namespace KeroseneSetup
{
    enum Mode
    {
        Install,
        Update,
        Repair,
        Addons,
        Remove
    }

    // Only known package paths are eligible for uninstall. Never execute a path from a receipt.
    sealed class Plan
    {
        public readonly Batch Batch;
        public readonly List<Target> Targets;
        public readonly Mode Action;
        readonly string home;
        readonly Release release;
        readonly List<Addon> addons;
        readonly bool? updates, workshop;
        readonly List<string> records;

        static string Id(Target t)
        {
            return Files.Hash(Files.Utf8.GetBytes(t.Mods.ToUpperInvariant()));
        }

        static string SetOption(string input, string key, string value, string remove)
        {
            string nl = input.Contains("\r\n") ? "\r\n" : "\n";
            var lines = input.Replace("\r\n", "\n").Split('\n').ToList();
            lines.RemoveAll(s => Regex.IsMatch(s,
                                               @"^\s*(" + key + (remove == null ? "" : "|" + remove) + @")\s*=",
                                               RegexOptions.IgnoreCase));
            while (lines.Count > 0 && lines.Last() == "")
                lines.RemoveAt(lines.Count - 1);
            lines.Add(key + "=" + value);
            return String.Join(nl, lines) + nl;
        }

        public static bool CheckEnabled(Target t, bool addon = false)
        {
            string key = addon ? "workshop_auto_addons" : "update_check";
            var matches = Regex.Matches(Files.Text(t.Settings), @"(?im)^\s*" + key + @"\s*=\s*(\d+)");
            return matches.Count == 0 ? !addon : matches[matches.Count - 1].Groups[1].Value != "0";
        }

        public Plan(string setupHome, Release source, Mode action, IEnumerable<Target> selected,
                    List<Addon> packages, bool? keepUpdated, bool? autoAddons = null)
        {
            Action = action;
            Targets = selected.ToList();
            home = setupHome;
            release = source;
            Batch = new Batch(home);
            addons = packages;
            updates = keepUpdated;
            workshop = autoAddons;
            Files.Require(Targets.Count > 0 &&
                              Targets.Select(t => t.Mods).Distinct(Files.CI).Count() == Targets.Count,
                          "Choose distinct installations.");
            Files.Require(action != Mode.Addons || packages.Count > 0, "Select at least one addon.");
            Files.Require(action != Mode.Remove || packages.Count == 0, "Uninstall cannot add plugins.");
            Addon.Validate(addons);
            string reg = Path.Combine(Path.GetDirectoryName(home), "installs.txt");
            if (action != Mode.Addons)
                records =
                    Files.Text(reg).Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries).ToList();
            foreach (var target in Targets)
                Prepare(target);
            if (action != Mode.Addons)
                Batch.Put(reg,
                          Files.Utf8.GetBytes(records.Count == 0 ? "" : String.Join("\r\n", records) + "\r\n"));
        }

        void Prepare(Target t)
        {
            Files.NoLinks(t.Mods);
            t.CheckClosed();
            t.Refresh();
            if (Action != Mode.Install)
                Files.Require(t.Installed, "No Kerosene.asi in " + t.Mods);
            Files.Require(!File.Exists(Path.Combine(t.Mods, @"mods\Kerosene.asi")),
                          "A second copy is nested under mods. Move the extra copy out before continuing.\n" +
                              t.Mods);
            if (Action == Mode.Addons)
            {
                Files.Require(File.Exists(t.Hook),
                              "ViceHook is missing. Repair Kerosene before installing addons.");
                CheckDuplicates(t);
                AddPlugins(t);
                return;
            }
            var package = release.Payload(t.Family);
            string receipt = Files.Under(home, @"Receipts\" + Id(t) + ".txt");
            var existing = new Dictionary<string, string>(Files.CI);
            foreach (var line in Files.Text(receipt).Split('\n'))
            {
                string[] pair = line.Trim().Split('|');
                if (pair.Length == 2 && Regex.IsMatch(pair[1], "^[a-f0-9]{64}$"))
                    existing[pair[0]] = pair[1];
            }
            records.RemoveAll(r => Files.CI.Equals(r.Split('|').Last().TrimEnd('\\'), t.Mods));
            if (Action == Mode.Remove)
            {
                Remove(t, package, existing, receipt);
                return;
            }

            if (t.Installed && Release.Valid(t.Version))
            {
                int compare = Release.Compare(t.Version, release.Tag);
                Files.Require(compare <= 0,
                              "A newer version is installed. Check for updates first.\n" + t.Mods);
                if (Action == Mode.Repair)
                    Files.Require(compare == 0, "Choose Update to move this copy to " + release.Tag + ".");
                if (Action == Mode.Update)
                    Files.Require(compare < 0, "No newer version selected for " + t.Name + ".");
            }
            CheckDuplicates(t);
            var manifest = new List<string>();
            foreach (var file in package.Data)
            {
                string dest = Files.Under(t.Mods, file.Key);
                Files.NoLinks(dest);
                string hash = Files.Hash(file.Value);
                string old = Files.Digest(dest);
                if (old != null && old != hash)
                {
                    if (file.Key == "Kerosene.asi" &&
                        (t.Version == release.Tag || t.Version == "unknown" ||
                         !existing.ContainsKey(file.Key) || existing[file.Key] != old))
                        Batch.Warnings.Add(
                            t.Name +
                            " has a different or unmanaged build of Kerosene. Replacing it could remove custom features. Back it up separately if you want to keep playing that build.");
                    if (file.Key == "ViceHook.dll")
                        Batch.Warnings.Add(t.Name + " has a different ViceHook.dll. Other plugins may use it.");
                    if (file.Key.StartsWith(@"Kerosene\themes\", StringComparison.OrdinalIgnoreCase))
                    {
                        Batch.Notes.Add("Kept your existing theme file: " + file.Key);
                        continue;
                    }
                }
                Batch.Put(dest, file.Value);
                if (file.Key != "ViceHook.dll" || old == null || existing.ContainsKey(file.Key))
                    manifest.Add(file.Key + "|" + hash);
            }
            Batch.Put(Files.Under(t.Mods, @"Kerosene\version.txt"), Files.Utf8.GetBytes(release.Tag + "\r\n"));
            if (t.Loader != null)
                PrepareLoader(t, package, existing, manifest);
            if (updates.HasValue || workshop.HasValue)
            {
                string settings = Files.Text(t.Settings);
                if (updates.HasValue)
                    settings = SetOption(settings, "update_check", updates.Value ? "1" : "0", null);
                if (workshop.HasValue)
                    settings = SetOption(settings, "workshop_auto_addons", workshop.Value ? "1" : "0", null);
                Batch.Put(t.Settings, Files.Utf8.GetBytes(settings));
            }
            if (t.Name == "Darner")
            {
                string path = Path.Combine(t.Root, "darner-settings.txt");
                var text = File.Exists(path) ? Files.Text(path) : "DARNER_MENU_SETTINGS_VERSION=3\r\n";
                Batch.Put(path, Files.Utf8.GetBytes(SetOption(text, "DARNER_MODS", "1", "DARNER_NO_MODS")));
                Batch.Notes.Add("Enable Darner mods in darner-settings.txt.");
            }
            if (t.Name == "Nerr")
                Batch.Notes.Add("In Nerr disable its own local DLL/ASI loader to avoid loading twice.");
            if (t.Name == "LARP-More-Better" && File.Exists(Path.Combine(t.Root, @"bin\xinput1_4.dll")))
                Batch.Warnings.Add(
                    "LARP-More-Better has its own loader. Check the existing xinput1_4.dll before proceeding.");
            Batch.Put(receipt, Files.Utf8.GetBytes(String.Join("\n", manifest)));
            string arg = t.Name == "MiniXS"    ? "minixs"
                         : t.Name == "Darner"  ? "darner"
                         : t.Key == "F7"       ? "victory"
                         : t.Name == "SHADDER" ? Path.GetDirectoryName(t.Root)
                                               : t.Root;
            records.Add(t.Name + "|" +
                        (t.Name == "MiniXS"   ? "any"
                         : t.Family == "larp" ? "larp"
                                              : "vd") +
                        "|" + arg + "|" + t.Mods);
            AddPlugins(t);
        }

        static void CheckDuplicates(Target t)
        {
            if (!Directory.Exists(t.Mods))
                return;
            foreach (string file in Directory.EnumerateFiles(t.Mods))
            {
                string ext = Path.GetExtension(file).ToLowerInvariant();
                if ((ext != ".asi" && ext != ".dll") || Files.CI.Equals(file, t.Asi) ||
                    Files.CI.Equals(file, t.Hook))
                    continue;
                Files.NoLinks(file);
                bool other = ext == ".asi"
                                 ? Files.HasText(file, "KEROSENE-VERSION:") ||
                                       (Files.HasText(file, "Despawn Previous") &&
                                        (Files.HasText(file, "[Kerosene] ") || Files.HasText(file, "[ViceVI]")))
                                 : Files.HasText(file, "no .asi plugins in the ViceHook folder");
                Files.Require(!other,
                              "Move this second copy outside the mods folder before installing:\n" + file);
            }
        }

        void PrepareLoader(Target t, Package p, Dictionary<string, string> previous, List<string> manifest)
        {
            Files.NoLinks(t.Loader);
            string old = Files.Digest(t.Loader), hash = Files.Hash(p.Loader);
            string prior;
            if (old != null && old != hash && (!previous.ContainsKey("@loader") || previous["@loader"] != old))
            {
                Batch.Warnings.Add(
                    "Replace a different xinput1_4.dll? This may stop another mod from working. Setup will save the original.\n" +
                    t.Loader);
                string restore = Files.Under(home, @"Originals\" + old + ".bak");
                var original = Files.Read(t.Loader, 64 * 1024 * 1024);
                Files.Require(Files.Hash(original) == old, "Loader changed. Review again.");
                if (!File.Exists(restore))
                    Batch.Put(restore, original);
                else
                    Files.Require(Files.Digest(restore) == old, "The previous loader backup changed.");
                manifest.Add("@original|" + old);
            }
            else if (previous.TryGetValue("@original", out prior))
                manifest.Add("@original|" + prior);
            if (old != hash || previous.ContainsKey("@loader"))
                manifest.Add("@loader|" + hash);
            Batch.Put(t.Loader, p.Loader);

            string dir = Path.GetDirectoryName(t.Loader), sdl = Path.Combine(dir, "SDL3.dll");
            if (p.Sdl != null && !File.Exists(Path.Combine(dir, "SDL3.keep")) && !File.Exists(sdl))
            {
                if (t.Exe != null && Files.HasText(t.Exe, "PlayStation pad connected"))
                    Batch.Notes.Add(t.Name + " handles PlayStation pads. Skipping optional SDL3.");
                else
                {
                    Batch.Put(sdl, p.Sdl);
                    manifest.Add("@sdl|" + Files.Hash(p.Sdl));
                }
            }
            else if (previous.TryGetValue("@sdl", out prior))
                manifest.Add("@sdl|" + prior);
        }

        void AddPlugins(Target t)
        {
            foreach (var a in addons)
                foreach (var entry in a.Data)
                {
                    string dest = Files.Under(t.Mods, entry.Key);
                    Files.NoLinks(dest);
                    var before = Files.Digest(dest);
                    if (before != null && before != Files.Hash(entry.Value))
                    {
                        if (entry.Key.Contains("\\"))
                        {
                            Batch.Notes.Add("Kept existing addon data: " + dest);
                            continue;
                        }
                        Batch.Warnings.Add("Back up and replace " + dest);
                    }
                    Batch.Put(dest, entry.Value);
                }
        }

        void Remove(Target t, Package p, Dictionary<string, string> owned, string receipt)
        {
            Files.Require(
                owned.Count > 0 || Files.Digest(t.Asi) == Files.Hash(p.Data["Kerosene.asi"]),
                "This copy isn't managed by Setup and differs from its official build. Back it up and remove it manually.");
            string hash;
            if (owned.Count > 0)
                Files.Require(owned.TryGetValue("Kerosene.asi", out hash) && Files.Digest(t.Asi) == hash,
                              "Kerosene.asi has changed outside Setup. Preserve it and remove it manually.");
            Batch.Put(t.Asi, null);
            foreach (var key in p.Data.Keys.Where(k => k.StartsWith(@"Kerosene\")))
            {
                if (!owned.TryGetValue(key, out hash))
                    continue;
                var path = Files.Under(t.Mods, key);
                Files.NoLinks(path);
                if (Files.Digest(path) == hash)
                    Batch.Put(path, null);
                else if (File.Exists(path))
                    Batch.Notes.Add("Kept modified file: " + key);
            }
            string version = Files.Under(t.Mods, @"Kerosene\version.txt");
            if (owned.Count != 0 && Files.Text(version).Trim() == t.Version)
                Batch.Put(version, null);
            bool shared = Directory.EnumerateFiles(t.Mods).Any(
                f => (Files.CI.Equals(Path.GetExtension(f), ".asi") && !Files.CI.Equals(f, t.Asi)) ||
                     (Files.CI.Equals(Path.GetExtension(f), ".dll") && !Files.CI.Equals(f, t.Hook)));
            if (!shared && owned.TryGetValue("ViceHook.dll", out hash) && Files.Digest(t.Hook) == hash)
            {
                Batch.Put(t.Hook, null);
                if (t.Loader != null && owned.TryGetValue("@loader", out hash) &&
                    Files.Digest(t.Loader) == hash)
                {
                    byte[] original = null;
                    string saved;
                    if (owned.TryGetValue("@original", out saved))
                    {
                        original =
                            Files.Read(Files.Under(home, @"Originals\" + saved + ".bak"), 64 * 1024 * 1024);
                        Files.Require(Files.Hash(original) == saved, "Original loader backup changed.");
                        Batch.Warnings.Add("Restore your original xinput1_4.dll in " + t.Name +
                                           " from backup.");
                    }
                    Batch.Put(t.Loader, original);
                }
                if (t.Loader != null && owned.TryGetValue("@sdl", out hash))
                {
                    var sdl = Path.Combine(Path.GetDirectoryName(t.Loader), "SDL3.dll");
                    if (!File.Exists(Path.Combine(Path.GetDirectoryName(t.Loader), "SDL3.keep")) &&
                        Files.Digest(sdl) == hash)
                        Batch.Put(sdl, null);
                }
            }
            else
                Batch.Notes.Add("Shared or pre-existing ViceHook and controller files stay in place.");
            if (owned.Count > 0)
                Batch.Put(receipt, null);
            else
                Batch.Notes.Add("No Setup receipt. Only the verified stock Kerosene.asi will be removed.");
        }
    }
}
