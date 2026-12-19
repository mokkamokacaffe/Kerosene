using System;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Collections.Generic;

namespace KeroseneSetup
{
    // The manual layout in docs/WORKSHOP.md. No package script, extraction or plugin load.
    sealed class Addon
    {
        public string Source, Name;
        public readonly Dictionary<string, byte[]> Data = new Dictionary<string, byte[]>(Files.CI);
        const int MaxBytes = 64 * 1024 * 1024;
        int size, visited;
        static readonly HashSet<string> Reserved = new HashSet<string>(
            ("kerosene vicehook vicevi vicehookloader sdl3 version winmm winhttp wininet dinput8 dinput dsound dxgi " +
             "d3d9 d3d10 d3d11 d3d12 d3dcompiler_47 opengl32 xinput1_3 xinput1_4 xinput9_1_0 kernel32 user32 " +
             "gdi32 advapi32 ws2_32 bcrypt crypt32 ntdll shell32 ole32 comctl32 dbghelp msvcp140 vcruntime140 " +
             "vcruntime140_1 ucrtbase amd_ags_x64 nvapi64 sl.interposer nvngx_dlss libxess ffx_fsr2_api_x64")
                .Split(' '),
            Files.CI);

        static bool Ignored(string name)
        {
            return Regex.IsMatch(name, @"^(?:readme|credits|license|licence|changelog)(?:\..*)?$|\.(?:pdf|md)$",
                                 RegexOptions.IgnoreCase);
        }

        static bool IsDll(byte[] b)
        {
            if (b.Length < 88 || b[0] != 'M' || b[1] != 'Z')
                return false;
            int p = BitConverter.ToInt32(b, 60);
            return p >= 64 && p <= b.Length - 24 && BitConverter.ToInt32(b, p) == 0x4550 &&
                   BitConverter.ToUInt16(b, p + 4) == 0x8664 &&
                   (BitConverter.ToUInt16(b, p + 22) & 0x2000) != 0;
        }

        void Add(string path, string rel)
        {
            Files.Require(rel.Length <= 160 &&
                              rel.Split('\\').All(s => Regex.IsMatch(s, @"^[A-Za-z0-9._ ()-]{1,64}$") &&
                                                       s == s.Trim() && !s.EndsWith(".")),
                          "Unsupported addon path: " + rel);
            Files.Under(Path.GetDirectoryName(Source), rel);
            string[] parts = rel.Split('\\');
            string ext = Path.GetExtension(rel).ToLowerInvariant();
            if (ext == ".asi" || ext == ".dll")
            {
                var stem = Path.GetFileNameWithoutExtension(rel);
                Files.Require(parts.Length == 1 && !Reserved.Contains(stem) &&
                                  !File.Exists(Path.Combine(Environment.SystemDirectory, stem + ".dll")),
                              "Reserved or nested plugin: " + rel);
            }
            else
            {
                Files.Require(Regex.IsMatch(ext, @"^\.(ini|txt|json|png|bin|cfg|toml|lua|dat|xml|csv)$"),
                              "Unsupported addon file: " + rel);
                Files.Require(
                    parts.Length > 1 &&
                        ((parts.Length >= 4 && Files.CI.Equals(parts[0], "Kerosene") &&
                          Files.CI.Equals(parts[1], "addons")) ||
                         (Files.CI.Equals(parts[0], Name) && !Files.CI.Equals(parts[0], "Kerosene-backup") &&
                          !Files.CI.Equals(parts[0], "mods"))),
                    "Addon data must live in its own folder: " + rel);
            }
            Files.Require(Data.Count < 64 && !Data.ContainsKey(rel),
                          "Too many files or a duplicate path: " + rel);
            var bytes = Files.Read(path, MaxBytes - size);
            if (ext == ".asi" || ext == ".dll")
            {
                Files.Require(IsDll(bytes), "Expected a 64-bit Windows plugin: " + rel);
                string text = System.Text.Encoding.ASCII.GetString(bytes);
                Files.Require(!text.Contains("KEROSENE-VERSION:") &&
                                  !text.Contains("no .asi plugins in the ViceHook folder"),
                              "A renamed Kerosene or ViceHook binary cannot be used as an addon.");
            }
            size += bytes.Length;
            Data.Add(rel, bytes);
        }

        void Walk(string root, string dir, int depth)
        {
            Files.Require(depth <= 5 && ++visited <= 128, "Addon folder is too large or too deep.");
            Files.NoLinks(dir);
            foreach (var path in Directory.EnumerateFileSystemEntries(dir))
            {
                Files.NoLinks(path);
                string name = Path.GetFileName(path);
                if (Directory.Exists(path))
                {
                    if (depth == 0 && Regex.IsMatch(name, "^(docs|source|licenses)$", RegexOptions.IgnoreCase))
                        continue;
                    Walk(root, path, depth + 1);
                }
                else if (!Ignored(name))
                    Add(path, path.Substring(root.Length + 1));
            }
        }

        public static Addon Open(string source)
        {
            source = Files.Full(source);
            Files.NoLinks(source);
            var a = new Addon { Source = source };
            if (File.Exists(source))
            {
                Files.Require(Files.CI.Equals(Path.GetExtension(source), ".asi"),
                              "Choose an extracted addon folder or .asi file.");
                a.Name = Path.GetFileNameWithoutExtension(source);
                a.Add(source, Path.GetFileName(source));
                return a;
            }
            Files.Require(Directory.Exists(source) && Path.GetDirectoryName(source) != null,
                          "Choose one extracted addon folder.");
            string root = source;
            for (int i = 0; i < 2 && !Directory.EnumerateFiles(root, "*.asi").Any(); i++)
            {
                string[] dirs = Directory.EnumerateDirectories(root).Take(2).ToArray();
                var mods = Path.Combine(root, "mods");
                if (Directory.Exists(mods))
                    root = mods;
                else if (dirs.Length == 1)
                    root = dirs[0];
                else
                    break;
                Files.NoLinks(root);
            }
            string[] asi = Directory.EnumerateFiles(root, "*.asi").Take(2).ToArray();
            Files.Require(
                asi.Length == 1,
                "Select one addon per folder, with one .asi at the top or under mods. Extract ZIPs first.");
            a.Name = Path.GetFileNameWithoutExtension(asi[0]);
            a.Walk(root, root, 0);
            Files.Require(a.Data.ContainsKey(a.Name + ".asi"), "Missing addon plugin.");
            return a;
        }

        public string Digest
        {
            get {
                return Files.Hash(Data[Name + ".asi"]);
            }
        }

        public static void Validate(IEnumerable<Addon> addons)
        {
            var files = new HashSet<string>(Files.CI);
            int count = 0;
            long total = 0;
            foreach (var a in addons)
            {
                total += a.size;
                Files.Require(++count <= 16 && total <= 256L * 1024 * 1024,
                              "Choose up to 16 addons and 256 MB at once.");
                foreach (var f in a.Data.Keys)
                    Files.Require(files.Add(f), "Two addons provide the same path: " + f);
            }
        }
    }
}
