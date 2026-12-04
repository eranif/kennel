# Media: the promo video

How the Kennel 3.0 promo was made. Follow the same steps for the next one.

```
media/
  promo/kennel-3.0-promo.mp4       the promo (1920x1080, 30 fps, about 110 s, music)
  promo/kennel-3.0-promo-4k.mp4    the same in 3840x2160
  promo/captures/                  the raw takes (needed to cut)
  promo/kennel-3.0/                the editable video project
    project.tsx  project-4k.tsx    the 1080p and 4K render settings
    scene.tsx                      the video: clips, camera moves, captions, title and end cards
    motion-plan.json               the shot list the video tool validates
    format-profile.json review.tsx imported by scene.tsx (from the tool's scaffold)
    cut-clips.ps1                  cuts the raw takes into public/*.mp4
    public/                        the clips and the logo that scene.tsx plays
    music/awesome/                 the music and its license metadata
    capture/setup.sh               builds the throw-away demo environment
    capture/agent.sh               the scripted stand-in for the AI agents
    capture/reset.ps1 k.ps1        start/stop the demo app; clicks, keys, screenshots, recording
```

## Tools

| Tool | Version | Job |
|---|---|---|
| [Claude Code](https://claude.com/claude-code) | | the AI agent that planned, recorded, edited and checked the video |
| [ai-promo-video](https://github.com/MendesCorporation/ai-promo-video) (MCP server, CLI, `create-ai-promo-video` skill) | 0.7.1 | project scaffold, plan validation, rendering, music search and mixing |
| Revideo (part of ai-promo-video) | 0.11.0 | renders `scene.tsx` (TypeScript) to video |
| ffmpeg / ffprobe | 9.0.2 | screen recording (`gdigrab`), cutting, contact sheets, the long music track |
| PowerShell | 7.7.0 | drives the app (Win32 mouse and keyboard calls) and runs the scripts |
| Node.js (MSYS2 `clang64`) | 26.13.1 | runs ai-promo-video |
| MSYS2 bash, WSL, SSH | | the demo projects and the Linux and remote sessions |

Project page of ai-promo-video: <https://github.com/MendesCorporation/ai-promo-video>

Install it with:

```powershell
npx.cmd --yes @apptrix/ai-promo-video install
```

It lives in `%LOCALAPPDATA%\ai-promo-video` (MCP server `dist\mcp\server.js`, CLI `dist\cli.js`);
the skill is in `%USERPROFILE%\.claude\skills\create-ai-promo-video`.

## How the video was made

1. In Claude Code: `/create-ai-promo-video`, "create a promo video for Kennel. We should focus on
   the agent session management, auto-detection, review-buddy, language server (kennel as IDE)".
2. The agent built a demo environment (`capture/setup.sh`), drove a build of Kennel on it and
   recorded its window, one take per feature.
3. It cut the takes (`cut-clips.ps1`), composed them (`scene.tsx`, `motion-plan.json`), rendered,
   added music and looked at sampled frames.
4. The user watched and asked for changes until it was right.

## Rules from the user's review

- The tabs stay **on top** for the whole video. One segment shows that they can be moved, then the
  video goes on with them on top.
- Show collapsing groups. The group that holds the active tab **cannot** be collapsed: collapse
  only the others.
- Keep the sidebar **thin**, so that the session view stays wide.
- Show that a sidebar tab can be dragged and docked elsewhere (Activity under Git / File Explorer).
- The point of the File Explorer (and Git view) is that it **follows the active session**.
- No "Coming soon" on the end card.

## What is real and what is not

- The video shows the **real app**, recorded from the screen.
- The **agents are scripted** (`capture/agent.sh`): same names as the real tools, a status report
  (OSC 7501) and fixed text. The end card says "Demo footage uses scripted agent sessions". Keep
  that line while the agents are scripted.
- Agent discovery over WSL and SSH, the Review Buddy loop, clangd, the file explorer and git are
  the app doing its work.
- The demo uses a temporary `HOME` (`C:\msys64\tmp\kdemo\home`). It never touches your `~/.kennel`.

## Requirements (Windows)

| What | Notes |
|---|---|
| A build of Kennel | `.build-release\installer\bin\kennel.exe` |
| MSYS2 in `C:\msys64` | `bash`, `git`, `ssh-keyscan`; `clang64` with `clangd` and `node` |
| ripgrep for Kennel | `%USERPROFILE%\.kennel\bin\rg.exe` (copied into the demo `HOME`) |
| WSL distribution | `Ubuntu-24.04`, with `git` and `clangd` |
| SSH server in that distribution | reachable as `127.0.0.1` with your Windows user name; key `%USERPROFILE%\.ssh\id_rsa` is authorized (referenced by path, never copied) |
| `ffmpeg`, `ffprobe` | on `PATH` |
| PowerShell 7, ai-promo-video | see above |

`setup.sh` deletes and recreates `C:\msys64\tmp\kdemo` and `/tmp/kdemo` in the distribution.

## 1. Record

Recording **needs the screen, mouse and keyboard**: ask the user first. Every action checks that
the demo window is in front, and stops if it is not. Only the demo window's rectangle is recorded
(ffmpeg `gdigrab`, 30 fps, H.264 CRF 16) into `media/promo/captures/`.

```powershell
. media\promo\kennel-3.0\capture\reset.ps1
Reset-Demo                      # rebuild the demo and start the app
Save-Shot look                  # captures\look.png: read the positions from it
Send-Click 815 107              # x, y inside the window; -Right for the right button
Send-Hover 951 107              # rest the pointer there
Send-Drag 1784 108 1665 1120    # drag from, to
Stop-DemoTree
```

**Click positions are fixed pixels** in a 1920x1200 window, found on a scaled (about 150 %)
display. Take a screenshot before and after each step, and fix the numbers if the UI changed.

### The takes

These are the commands that made the 3.0 takes. Run them take by take, in this order; each block
starts in the state the one above left, unless it begins with `Reset-Demo`. Watch every take.

```powershell
# shot1-discovery: the first-start scan for agents (WSL, SSH)
Reset-Demo
Start-Rec shot1-discovery 12; Start-Sleep 1; Send-Click 533 651 1200; Send-Click 1202 716 300; Wait-Rec
Send-Click 1289 645 800; Send-Click 1784 108 1200          # close the result, Activity tab

# shot2-sessions: switching sessions, the Activity View
Start-Rec shot2-sessions 15; Start-Sleep 2; Send-Click 815 107 2200; Send-Click 1060 107 2000
Send-Click 1280 107 2000; Send-Click 388 107 1800; Send-Click 160 107 1500; Wait-Rec

# shot7-groups: tabs on top, collapsing and expanding groups
Start-Rec shot7-groups 13; Start-Sleep 1; Send-Hover 200 107 1300; Send-Hover 815 107 800
Send-Click 951 107 1100; Send-Hover 990 107 700; Send-Click 1118 107 1400
Send-Click 945 116 1200; Send-Hover 600 600 100; Send-Click 850 116 1200; Wait-Rec

# shot14-left: move the tabs to the left, collapse groups there
Send-Click 951 107; Send-Click 1118 107                    # the menu needs empty tab bar space
Start-Rec shot14-left 18; Start-Sleep 1; Send-Click 1200 107 900 -Right; Send-Hover 1400 209 900
Send-Click 1631 279 1500; Send-Click 150 268 1200; Send-Click 150 347 1200; Send-Hover 150 91 1200
Send-Click 150 347 1100; Send-Click 150 347 1100; Wait-Rec
Send-Click 200 700 900 -Right; Send-Hover 400 802 900; Send-Click 630 802 1500   # back to the top

# shot8-switcher: Ctrl+Tab (Ctrl is held down so the switcher stays open)
Send-Click 190 107 800; Send-Hover 600 700 600
Start-Rec shot8-switcher 11; Start-Sleep 1; Send-CtrlTab 3 900; Start-Sleep 1; Send-CtrlTab 2 900; Wait-Rec

# shot9-goto: Goto Anything
Send-Click 190 107 800; Send-Hover 600 700 600
Start-Rec shot9-goto 10; Start-Sleep 1; Send-Keys '^+p' 1500; Send-Text 'sess' 220; Start-Sleep 1
Send-Keys '{BACKSPACE}{BACKSPACE}{BACKSPACE}{BACKSPACE}' 300; Send-Text 'infra' 180
Start-Sleep -Milliseconds 800; Send-Keys '{ENTER}' 1000; Wait-Rec

# shot10-resource: Open Resource
Send-Click 190 107 800; Send-Hover 600 700 600
Start-Rec shot10-resource 10; Start-Sleep 1; Send-Keys '^+r' 2000; Send-Text 'sched' 220
Start-Sleep 1; Send-Keys '{ENTER}' 1500; Wait-Rec

# shot12-sidebar: hide and show the sidebar
Send-Click 1650 108 1200; Send-Hover 900 900 600           # File Explorer tab
Start-Rec shot12-sidebar 8; Start-Sleep 1; Send-Keys '^m' 2500; Send-Keys '^m' 2500; Wait-Rec

# shot11-explorer: the File Explorer follows the active session
Start-Rec shot11-explorer 17; Start-Sleep 2; Send-Click 400 107 2800; Send-Click 815 107 2800
Send-Click 1280 107 3000; Send-Click 190 107 2500; Wait-Rec

# shot13-git: the Git view follows the session, then a diff
Send-Click 1490 108 1500; Send-Click 125 163 1000          # Git tab; the agent, not the file
Start-Rec shot13-git 16; Start-Sleep 1; Send-Click 400 107 2500; Send-Click 590 107 2500
Send-Click 190 107 2200; Send-Click 1658 297 80; Send-Click 1658 297 3500; Wait-Rec

# shot15-dock: drag the Activity tab under Git and File Explorer
Reset-Demo; Send-Click 1326 716 1500; Send-Click 1784 108 1500     # cancel the scan, Activity tab
Send-Hover 900 900 600
Start-Rec shot15-dock 17; Start-Sleep -Milliseconds 1500; Send-Drag 1784 108 1665 1120 60 2200
Send-Click 1727 108 2000; Send-Click 400 107 2800; Send-Click 190 107 2000; Wait-Rec

# shot3-review: Review Buddy: review, findings, fix, clean
Reset-Demo; Send-Click 1326 716 1500; Send-Click 1784 108 1500; Send-Click 141 151 1800
Start-Rec shot3-review 36; Start-Sleep 3; Send-Click 865 624 800; Send-Click 888 713 500; Wait-Rec
Send-Click 951 611 900                                     # Ok, Close Review Buddy

# shot4-ide: completion, Find Definition, Document Outline, references (clangd)
Send-Keys '^+r' 1200; Send-Text 'main.cpp' 80; Start-Sleep 1; Send-Keys '{ENTER}' 3500
Send-Hover 900 900 500
Start-Rec shot4-ide 34; Start-Sleep 1; Send-Click 600 678 600; Send-Text '  scheduler.' 110
Start-Sleep 3; Send-Keys '{DOWN}' 500; Send-Keys '{DOWN}' 800; Send-Keys '{ESC}' 500
Send-Keys '+{HOME}' 200; Send-Keys '{BACKSPACE}' 700; Send-Click 557 570 700
Send-Keys '{F12}' 3000; Send-Keys '^+o' 2000; Send-Text 'next' 150; Start-Sleep 2
Send-Keys '{ENTER}' 1500; Send-Keys '+{F12}' 3500; Wait-Rec

# shot5-linux: a file in WSL, a session over SSH
Reset-Demo; Send-Click 1326 716 1500; Send-Click 1650 108 800; Send-Click 1060 107 4000
Send-Hover 900 900 500
Start-Rec shot5-linux 24; Start-Sleep 2; Send-Keys '^+r' 2000; Send-Text 'sched' 150; Start-Sleep 2
Send-Keys '{ENTER}' 4500; Send-Click 1280 107 3500; Wait-Rec
Stop-DemoTree
```

How the app behaves while it is driven:

- The sidebar width is the `auiLayout` line (`dock_size(2,0,0)`) in the demo `.persist.json`,
  written by `setup.sh`.
- On top tabs, the collapse button shows only while a tab is hovered. The tab bar menu
  (Tab Position) opens on an **empty** place of the bar.
- A sidebar tab docks below the others when it is dropped near the bottom of the sidebar.

## 2. Cut the clips

```powershell
pwsh media\promo\kennel-3.0\cut-clips.ps1
```

Each line is `name, take, in, out, length` (shorter than `out-in` plays faster). New takes have
other timings: make a contact sheet, find the seconds, and edit the lines.

```powershell
ffmpeg -i media\promo\captures\shot3-review.mp4 -vf "fps=1,scale=420:-1,tile=4x9" -frames:v 1 sheet.png
```

The crop (`1902:1160`) removes the status bar, which shows `user@host`.

## 3. Edit the video

- `scene.tsx`: the `clips` list (order, length, camera moves in clip pixels, captions) and the title
  and end cards (version, tagline).
- A clip length must not be longer than the file cut for it plus its 1 s held last frame.
- `motion-plan.json`: keep shot times equal to the sum of the clip lengths (the title card is 5 s,
  the end card 5 s).

## 4. Render

```powershell
$p = "$PWD\media\promo\kennel-3.0"
$r = "$env:LOCALAPPDATA\ai-promo-video"
# Needed under MSYS2's node, which looks for a rolldown binding that is not installed:
$env:NAPI_RS_NATIVE_LIBRARY_PATH = "$r\node_modules\@rolldown\binding-win32-x64-msvc\rolldown-binding.win32-x64-msvc.node"

node "$r\dist\cli.js" advanced:validate-plan "$p\motion-plan.json"
node "$r\dist\cli.js" advanced:render "$p\project.tsx" --output "$p\render-silent.mp4" --max-render-time 1800
node "$r\dist\cli.js" advanced:render "$p\project-4k.tsx" --output "$p\render-4k.mp4" --max-render-time 5400
```

`project-4k.tsx` only differs in its size; `scene.tsx` scales its 1920x1080 layout to it. The takes
are screen pixels (1902x1160), so in 4K the close zooms are enlarged footage, while captions and
cards are drawn at full resolution.

## 5. Add the music

Use the `mix_music` tool of the MCP server once for each render:

- `inputVideo` `render-silent.mp4`, `output` `..\kennel-3.0-promo.mp4`
  (4K: `render-4k.mp4` to `..\kennel-3.0-promo-4k.mp4`)
- `music` `music\awesome\awesome-long.mp3`, `baseVolume` 0.4, `loop` false
- `envelope` (time:volume) 0:0, 1:1, end−5:1, end−4.2:1.15, end−2.3:0.9, end−0.1:0
  (the last point must be inside the video)

The track is "Awesome electronic beat" by eliot-beats, **CC0 1.0**,
<https://freesound.org/people/eliot-beats/sounds/544847>, found with the tool's `search_music`
and fetched with `download_music`. Keep the license metadata next to the track.

`awesome-long.mp3` (131 s) is that track with its middle repeated, because alone (59 s) it is
shorter than the video. It was made with:

```powershell
$t = "$p\music\awesome\openverse-d815d2a1-5bca-4912-8436-59eb47cd9a9d.mp3"
ffmpeg -y -i $t -filter_complex "[0:a]atrim=1:56,asetpts=PTS-STARTPTS[a];[0:a]atrim=16:56,asetpts=PTS-STARTPTS[b];[0:a]atrim=16:56,asetpts=PTS-STARTPTS[c];[a][b]acrossfade=d=2:c1=qsin:c2=qsin[ab];[ab][c]acrossfade=d=2:c1=qsin:c2=qsin[o]" -map "[o]" -b:a 192k "$p\music\awesome\awesome-long.mp3"
```

## 6. Check

Make contact sheets of the final video and look at them. Look for private data (user names, hosts,
real paths, other windows).

```powershell
ffmpeg -i media\promo\kennel-3.0-promo.mp4 -vf "fps=1/2,scale=480:-1,tile=4x5" sheet-%d.png
```

Delete the `render-*` files and `.vite` in the project folder after.

## Problems we hit

| Problem | Cause and fix |
|---|---|
| The renderer fails to start | The rolldown binding under MSYS2's node: set `NAPI_RS_NATIVE_LIBRARY_PATH` (step 4). |
| `setup.sh` fails: `kennel.log` is busy | A demo process that just ended still holds it. `reset.ps1` waits and retries. |
| A screenshot shows only a tooltip | The tooltip became the "main window". `k.ps1` stores the window handle at the start. |
| Open Resource: "The files could not be listed" | No `rg.exe` in the demo `HOME` (see Requirements). |
| Stray `C:` folders appear in the repo | MSYS converted a path given to `wsl.exe`. `setup.sh` sets `MSYS2_ARG_CONV_EXCL="*"`. |
| The music ends before the video | Extend the track (step 5). |
| The WSL terminal shows `/mnt/c/tmp/kdemo/engine` | The session is `/tmp/kdemo/engine`; a `C:\tmp\kdemo\engine` existed. Not investigated. |
