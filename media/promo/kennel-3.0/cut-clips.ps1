# Cuts the raw takes in ..\captures into the clips that scene.tsx plays (public\).
# Run it again after a new recording; the in/out times belong to the takes.
$ErrorActionPreference = 'Stop'
$takes = Join-Path $PSScriptRoot '..\captures'
$public = Join-Path $PSScriptRoot 'public'
# The window without its status bar (it shows user@host).
$crop = 'crop=1902:1160:0:0'

# name, take, in, out, length in the video (shorter than out-in plays faster)
$clips = @(
  @('scan',      'shot1-discovery',  0.6,  3.0, 2.4),
  @('found',     'shot1-discovery',  3.4, 11.9, 4.6),
  @('sessions',  'shot2-sessions',   1.8, 11.6, 7.0),
  @('groups',    'shot7-groups',     1.4, 10.6, 6.5),
  @('left',      'shot14-left',      1.4, 12.4, 7.0),
  @('switcher',  'shot8-switcher',   1.4,  9.4, 5.4),
  @('goto',      'shot9-goto',       1.4,  9.2, 5.4),
  @('resource',  'shot10-resource',  1.6,  7.8, 4.2),
  @('sidebar',   'shot12-sidebar',   0.8,  6.2, 4.2),
  @('dock',      'shot15-dock',      1.2, 13.8, 9.0),
  @('explorer',  'shot11-explorer',  1.8, 15.0, 9.0),
  @('git',       'shot13-git',       1.2, 12.6, 7.4),
  @('completion','shot4-ide',        2.2,  8.8, 3.8),
  @('outline',   'shot4-ide',        9.8, 19.4, 4.4),
  @('refs',      'shot4-ide',       19.8, 23.0, 2.4),
  @('wsl',       'shot5-linux',      5.0, 11.4, 3.2),
  @('ssh',       'shot5-linux',     12.6, 16.2, 3.0)
)

foreach ($c in $clips) {
  $name, $take, $from, $to, $len = $c
  $filter = "trim=${from}:${to},setpts=(PTS-STARTPTS)*($len/($to-$from)),fps=30,$crop," +
    'tpad=stop_mode=clone:stop_duration=1'
  & ffmpeg -v error -y -i "$takes\$take.mp4" -vf $filter -an -c:v libx264 -crf 12 -pix_fmt yuv420p "$public\$name.mp4"
  if ($LASTEXITCODE -ne 0) { throw "ffmpeg failed: $name" }
}

# Review Buddy: the long loop plays faster, the verdict in real time.
$review = '[0:v]trim=2.0:24.8,setpts=(PTS-STARTPTS)*(8.6/22.8),fps=30[a];' +
  '[0:v]trim=24.8:27.6,setpts=PTS-STARTPTS,fps=30[b];' +
  "[a][b]concat=n=2:v=1,$crop,tpad=stop_mode=clone:stop_duration=1[v]"
& ffmpeg -v error -y -i "$takes\shot3-review.mp4" -filter_complex $review -map '[v]' -an -c:v libx264 -crf 12 -pix_fmt yuv420p "$public\review.mp4"
if ($LASTEXITCODE -ne 0) { throw 'ffmpeg failed: review' }

# The enlarged Activity View card: only that panel, before the review starts.
& ffmpeg -v error -y -t 3.2 -i "$takes\shot3-review.mp4" -vf 'fps=30,crop=466:236:1434:84,loop=loop=3:size=96:start=0,setpts=N/30/TB' -an -c:v libx264 -crf 12 -pix_fmt yuv420p "$public\activity.mp4"
if ($LASTEXITCODE -ne 0) { throw 'ffmpeg failed: activity' }
Remove-Item "$public\diff.mp4" -Confirm:$false -ErrorAction SilentlyContinue
