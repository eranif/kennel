# Releasing a new Kennel version

`X.Y.Z` is the new version. Commits are signed off (`git commit -s`). Commit, tag and push
only when the user says so.

## 1. Prepare (`main`)

- [ ] Set the version in `CMakeLists.txt` (`PROJECT_VERSION`) and `src/core/Version.h`
      (`kAppVersion`). The installer and the macOS bundle take it from CMake.
- [ ] Write `release-notes/RELEASE_NOTES_X_Y.md` (list the changes: `git log <last tag>..HEAD`,
      and the `wxTerminalEmulator` log if its `GIT_TAG` changed).
- [ ] Build with `./build.sh`, run clang-format, and test the changes.
- [ ] Commit and push.

## 2. Tag

- [ ] `git tag -a X.Y.Z -m 'Kennel X.Y.Z'` (no `v` prefix).
- [ ] `git push origin X.Y.Z`

## 3. Package and publish

- [ ] macOS: `./build.sh package` with `KENNEL_PASSWORD` set (signs and notarizes). Output:
      `.build-release/kennel-macOS_<macOS version>_arm64.zip`.
- [ ] Windows (MSYS2 CLANG64): `./build.sh package`. Output:
      `.build-release/kennel-X.Y.Z-amd64-installer.exe`.
- [ ] Publish the GitHub release `X.Y.Z` with both files and a short message.

## 4. Update the links (only after the release is published)

The macOS file name changes with the macOS version of the build machine: use the real name.

- [ ] `README.md` (`main`): version badge, both download links, release notes link.
- [ ] `index.html` (`gh-pages` branch): both download links, release notes link.
- [ ] `root@codelite.org:/var/www/html/kennel/kennel-releases.json`: `version` and
      `download_url` for `linux`, `macOS` and `windows`.
- [ ] Check that every new link downloads.

## For a major version

- [ ] New promo video (see `media/AGENTS.md`), and its name and text in `README.md` and
      `gh-pages`.
