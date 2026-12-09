# Winget Packaging for Lucid Quran

These manifests follow the Winget 1.6.0 portable-zip schema and match the published `v1.0.0` GitHub Release asset (`LucidQuran-windows-x64.zip`).

## Submit to `microsoft/winget-pkgs`

1. Fork and clone `https://github.com/microsoft/winget-pkgs` (or run `gh repo fork microsoft/winget-pkgs --clone`).
2. Copy the manifest directory into your fork:
   ```bash
   mkdir -p winget-pkgs/manifests/t/Trikooo/LucidQuran/1.0.0
   cp winget/manifests/t/Trikooo/LucidQuran/1.0.0/*.yaml winget-pkgs/manifests/t/Trikooo/LucidQuran/1.0.0/
   ```
3. Commit on a branch and open a pull request to `microsoft/winget-pkgs`:
   ```bash
   cd winget-pkgs
   git checkout -b trikooo-lucidquran-1.0.0
   git add manifests/t/Trikooo/LucidQuran/1.0.0
   git commit -m "New package: Trikooo.LucidQuran version 1.0.0"
   git push -u origin trikooo-lucidquran-1.0.0
   gh pr create --repo microsoft/winget-pkgs --title "New package: Trikooo.LucidQuran version 1.0.0" --body "Adds Lucid Quran v1.0.0 portable Windows x64 release."
   ```

Once merged, Windows users can install with:
```powershell
winget install Trikooo.LucidQuran
```
