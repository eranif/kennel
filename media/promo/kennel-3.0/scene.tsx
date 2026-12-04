/** @jsxImportSource @revideo/2d/lib */
import {Gradient, Img, Layout, Node, Rect, Txt, Video, makeScene2D} from '@revideo/2d';
import {all, createRef, delay, easeInOutCubic, easeOutCubic, linear, waitFor} from '@revideo/core';
import profile from './format-profile.json';
import {createReviewRegistry, ReviewOverlay} from './review';

const SRC_W = 1902;
const SRC_H = 1160;
const MASK_W = 1680;
const MASK_H = 850;
const STAGE_Y = 85;
const FULL = MASK_H / SRC_H;
const INK = '#f4f7fb';
const MUTED = '#9aa8bd';
const ACCENT = '#5aa9ff';
const FONT = 'Segoe UI, Arial';

type Cam = {at: number; dur: number; x: number; y: number; z: number};
type Caption = {at: number; kicker: string; text: string};
type Clip = {file: string; len: number; start: [number, number, number]; moves: Cam[]; captions: Caption[]};

const whole: [number, number, number] = [951, 580, FULL];

const clips: Clip[] = [
  {file: 'scan', len: 2.4, start: whole, moves: [{at: 0.15, dur: 0.9, x: 950, y: 590, z: 1.4}],
    captions: [{at: 0, kicker: 'AUTO-DETECTION', text: 'Pick the machines to check'}]},
  {file: 'found', len: 4.6, start: whole, moves: [{at: 1.2, dur: 1.0, x: 940, y: 550, z: 1.45}],
    captions: [
      {at: 0, kicker: 'AUTO-DETECTION', text: 'Kennel looks for your agents'},
      {at: 1.6, kicker: 'WSL · SSH', text: 'Found, and ready to launch'},
    ]},
  {file: 'sessions', len: 7, start: whole, moves: [],
    captions: [
      {at: 0, kicker: 'SESSION MANAGEMENT', text: 'Every agent session, side by side'},
      {at: 3.2, kicker: 'ACTIVITY VIEW', text: 'See who is working, waiting or done'},
    ]},
  {file: 'groups', len: 6.5, start: whole, moves: [{at: 0.1, dur: 0.9, x: 760, y: 330, z: 1.25}],
    captions: [
      {at: 0, kicker: 'TAB GROUPS', text: 'Collapse the groups you do not need'},
      {at: 3.3, kicker: 'TAB GROUPS', text: 'The group you are working in stays open'},
    ]},
  {file: 'left', len: 7, start: whole, moves: [{at: 0.1, dur: 0.6, x: 1300, y: 300, z: 1.15}, {at: 1.8, dur: 0.8, x: 520, y: 380, z: 1.3}],
    captions: [
      {at: 0, kicker: 'TAB POSITION', text: 'Move the tabs to another side'},
      {at: 3.0, kicker: 'TABS ON THE LEFT', text: 'Same groups, the active one stays open'},
    ]},
  {file: 'switcher', len: 5.4, start: whole, moves: [{at: 0.1, dur: 0.9, x: 760, y: 340, z: 1.2}],
    captions: [{at: 0, kicker: 'CTRL + TAB', text: 'Switch sessions from the keyboard'}]},
  {file: 'goto', len: 5.4, start: whole, moves: [{at: 0.6, dur: 1.2, x: 950, y: 420, z: 1.0}],
    captions: [{at: 0, kicker: 'CTRL + SHIFT + P', text: 'Goto Anything'}]},
  {file: 'resource', len: 4.2, start: whole, moves: [{at: 0.2, dur: 0.8, x: 700, y: 330, z: 1.15}, {at: 2.8, dur: 0.8, x: 700, y: 480, z: 0.9}],
    captions: [{at: 0, kicker: 'CTRL + SHIFT + R', text: 'Open any file in the project'}]},
  {file: 'sidebar', len: 4.2, start: whole, moves: [],
    captions: [{at: 0, kicker: 'CTRL + M', text: 'Hide the sidebar when you want the room'}]},
  {file: 'dock', len: 9, start: whole, moves: [],
    captions: [
      {at: 0, kicker: 'FLEXIBLE SIDEBAR', text: 'Drag a tab where you want it'},
      {at: 2.9, kicker: 'FLEXIBLE SIDEBAR', text: 'Activity, docked under the files'},
    ]},
  {file: 'explorer', len: 9, start: whole, moves: [{at: 0.4, dur: 1.2, x: 951, y: 450, z: 0.9}],
    captions: [
      {at: 0, kicker: 'FILE EXPLORER', text: 'The tree follows the active session'},
      {at: 5.0, kicker: 'FILE EXPLORER', text: 'On this PC or over SSH'},
    ]},
  {file: 'git', len: 7.4, start: whole, moves: [{at: 5.4, dur: 1.0, x: 820, y: 450, z: 0.98}],
    captions: [
      {at: 0, kicker: 'GIT VIEW', text: 'Changes of the session you are in'},
      {at: 4.9, kicker: 'GIT VIEW', text: 'Review the diff before you commit'},
    ]},
  {file: 'review', len: 11.4, start: whole, moves: [
      {at: 1.0, dur: 1.2, x: 760, y: 640, z: 0.95},
      {at: 8.8, dur: 0.8, x: 940, y: 550, z: 1.3},
    ],
    captions: [
      {at: 0, kicker: 'REVIEW BUDDY', text: 'A second agent reviews the work'},
      {at: 3.4, kicker: 'REVIEW BUDDY', text: 'Findings go back and get fixed'},
      {at: 6.6, kicker: 'REVIEW BUDDY', text: 'Round after round, until it is clean'},
    ]},
  {file: 'completion', len: 3.8, start: [720, 600, 1.05], moves: [{at: 0, dur: 3.8, x: 700, y: 680, z: 1.28}],
    captions: [{at: 0, kicker: 'LANGUAGE SERVERS', text: 'Code completion, right beside your agent'}]},
  {file: 'outline', len: 4.4, start: [720, 520, 1.1], moves: [{at: 0.5, dur: 3.2, x: 700, y: 460, z: 1.25}],
    captions: [{at: 0, kicker: 'NAVIGATE', text: 'Find definition and document outline'}]},
  {file: 'refs', len: 2.4, start: [700, 640, 0.9], moves: [{at: 0.2, dur: 1.6, x: 640, y: 860, z: 1.15}],
    captions: [{at: 0, kicker: 'NAVIGATE', text: 'Find every reference'}]},
  {file: 'wsl', len: 3.2, start: [820, 470, 0.9], moves: [{at: 0, dur: 3.2, x: 760, y: 430, z: 1.0}],
    captions: [{at: 0, kicker: 'WSL', text: 'Edit files inside your Linux distro'}]},
  {file: 'ssh', len: 3.0, start: whole, moves: [{at: 0, dur: 3.0, x: 760, y: 500, z: 0.9}],
    captions: [{at: 0, kicker: 'SSH', text: 'Run agents on remote hosts'}]},
];

function place(x: number, y: number, z: number): {pos: [number, number]; scale: number} {
  const clamp = (value: number, half: number, size: number) =>
    half * 2 >= size ? size / 2 : Math.min(size - half, Math.max(half, value));
  const cx = clamp(x, MASK_W / 2 / z, SRC_W);
  const cy = clamp(y, MASK_H / 2 / z, SRC_H);
  return {pos: [-(cx - SRC_W / 2) * z, -(cy - SRC_H / 2) * z], scale: z};
}

export default makeScene2D('composition', function* (view) {
  view.fill('#0a0e15');
  // The layout is in 1920x1080 units: project-4k.tsx renders it twice as large.
  const root = createRef<Node>();
  view.add(<Node ref={root} scale={view.width() / profile.width} />);
  const review = createReviewRegistry({
    width: profile.width,
    height: profile.height,
    safeAreaPixels: profile.safeAreaPixels,
  });

  const glow = createRef<Rect>();
  const world = createRef<Layout>();
  const overlay = <ReviewOverlay registry={review} />;
  root().add(<Rect ref={glow} size={[1800, 1800]} position={[-500, -240]}
    fill={new Gradient({type: 'radial', from: 0, to: 0, fromRadius: 0, toRadius: 900,
      stops: [{offset: 0, color: '#1b3358cc'}, {offset: 0.55, color: '#1b335850'}, {offset: 1, color: '#1b335800'}]})} />);
  root().add(<Layout ref={world} />);
  root().add(overlay);
  yield glow().position([520, 260], 110, linear);

  // ---- Hook ---------------------------------------------------------------
  const hook = createRef<Node>();
  const line1 = createRef<Txt>();
  const line2 = createRef<Txt>();
  const chipRow = createRef<Layout>();
  const names = ['Claude Code', 'Codex', 'Kiro CLI', 'OpenCode'];
  const places = ['This PC', 'WSL', 'SSH hosts'];
  const chip = (label: string, color: string, x: number, y: number) => (
    <Rect position={[x, y]} size={[290, 78]} radius={18} fill={'#141c2a'} stroke={color} lineWidth={2}>
      <Txt text={label} fontFamily={FONT} fontSize={34} fontWeight={600} fill={INK} />
    </Rect>
  );
  world().add(<Node ref={hook}>
    <Txt ref={line1} y={-250} text={'Agents everywhere.'} fontFamily={FONT} fontSize={92} fontWeight={700} fill={INK} opacity={0} />
    <Txt ref={line2} y={-130} text={'Which one is waiting for you?'} fontFamily={FONT} fontSize={60} fill={ACCENT} opacity={0} />
    <Layout ref={chipRow} y={150} opacity={0}>
      {names.map((n, i) => chip(n, '#3a4a66', -480 + i * 320, 0))}
      {places.map((p, i) => chip(p, ACCENT, -320 + i * 320, 140))}
    </Layout>
  </Node>);
  review.register({id: 'hook-title', role: 'text', ref: line1, source: 'scene.tsx hook line1', constrainTo: 'safe-area'});
  review.register({id: 'hook-sub', role: 'text', ref: line2, source: 'scene.tsx hook line2', constrainTo: 'safe-area'});

  yield* all(line1().opacity(1, 0.5), line1().y(-270, 0.7, easeOutCubic));
  yield* delay(0.5, all(chipRow().opacity(1, 0.6), chipRow().y(110, 0.9, easeOutCubic)));
  yield* delay(0.4, all(line2().opacity(1, 0.5), line2().y(-150, 0.7, easeOutCubic)));
  yield chipRow().scale(1.05, 2.0, linear);
  yield* waitFor(1.2);
  yield* all(hook().opacity(0, 0.4), hook().scale(1.08, 0.4, easeInOutCubic));
  hook().remove();

  // ---- Product ------------------------------------------------------------
  const kicker = createRef<Txt>();
  const headline = createRef<Txt>();
  const stage = createRef<Rect>();
  world().add(<Rect ref={stage} y={STAGE_Y} size={[MASK_W, MASK_H]} clip opacity={0} />);
  world().add(<Txt ref={kicker} y={-462} text={' '} fontFamily={FONT} fontSize={26} fontWeight={700} letterSpacing={4} fill={ACCENT} />);
  world().add(<Txt ref={headline} y={-408} text={' '} fontFamily={FONT} fontSize={54} fontWeight={700} fill={INK} />);
  review.register({id: 'kicker', role: 'caption', ref: kicker, source: 'scene.tsx kicker', constrainTo: 'safe-area'});
  review.register({id: 'headline', role: 'caption', ref: headline, source: 'scene.tsx headline', constrainTo: 'safe-area'});
  yield stage().opacity(1, 0.3);

  function* caption(item: Caption) {
    yield* all(headline().opacity(0, 0.12), kicker().opacity(0, 0.12));
    kicker().text(item.kicker);
    headline().text(item.text);
    headline().y(-394);
    yield* all(headline().opacity(1, 0.25), kicker().opacity(1, 0.25), headline().y(-408, 0.35, easeOutCubic));
  }

  function* captions(items: Caption[]) {
    let time = 0;
    for (const item of items) {
      yield* waitFor(item.at - time);
      yield* caption(item);
      time = item.at + 0.47;
    }
  }

  function* camera(video: Video, moves: Cam[]) {
    let time = 0;
    for (const move of moves) {
      yield* waitFor(move.at - time);
      const target = place(move.x, move.y, move.z);
      yield* all(video.position(target.pos, move.dur, easeInOutCubic), video.scale(target.scale, move.dur, easeInOutCubic));
      time = move.at + move.dur;
    }
  }

  function* activityCard() {
    const card = createRef<Layout>();
    world().add(<Layout ref={card} position={[460, 290]} opacity={0}>
      <Rect size={[606, 308]} radius={16} clip stroke={ACCENT} lineWidth={4} fill={'#1a1a1a'}
        shadowColor={'#000000cc'} shadowBlur={60}>
        <Video src={'/activity.mp4'} size={[592, 300]} play={true} />
      </Rect>
    </Layout>);
    yield* all(card().opacity(1, 0.45), card().y(250, 0.6, easeOutCubic));
    yield* waitFor(5.4);
    card().remove();
  }

  for (const clip of clips) {
    const video = createRef<Video>();
    const from = place(...clip.start);
    stage().add(<Video ref={video} src={`/${clip.file}.mp4`} size={[SRC_W, SRC_H]}
      position={from.pos} scale={from.scale} play={true} />);
    yield captions(clip.captions);
    yield camera(video(), clip.moves);
    if (clip.file === 'sessions') yield delay(1.0, activityCard());
    yield* waitFor(clip.len);
    video().remove();
  }

  // ---- Close --------------------------------------------------------------
  const end = createRef<Layout>();
  const logo = createRef<Img>();
  const title = createRef<Txt>();
  const soon = createRef<Txt>();
  const platforms = createRef<Txt>();
  const link = createRef<Rect>();
  const note = createRef<Txt>();
  stage().remove();
  kicker().remove();
  headline().remove();
  world().add(<Layout ref={end} opacity={0} scale={0.96}>
    <Img ref={logo} src={'/kennel.svg'} size={[190, 190]} y={-270} />
    <Txt ref={title} y={-80} text={'Kennel 3.0'} fontFamily={FONT} fontSize={128} fontWeight={800} fill={INK} />
    <Txt ref={soon} y={40} text={'One home for your AI agents.'} fontFamily={FONT} fontSize={44} fill={ACCENT} />
    <Txt ref={platforms} y={140} text={'macOS  ·  Windows  ·  Linux'} fontFamily={FONT} fontSize={36} fill={MUTED} />
    <Rect ref={link} y={265} size={[700, 92]} radius={46} fill={'#162338'} stroke={ACCENT} lineWidth={3}>
      <Txt text={'github.com/eranif/kennel'} fontFamily={FONT} fontSize={38} fontWeight={600} fill={INK} />
    </Rect>
    <Txt ref={note} y={440} text={'Demo footage uses scripted agent sessions'} fontFamily={FONT} fontSize={22} fill={MUTED} />
  </Layout>);
  review.register({id: 'end-logo', role: 'logo', ref: logo, source: 'scene.tsx logo', constrainTo: 'safe-area', center: 'frame', centerAxis: 'x'});
  review.register({id: 'end-title', role: 'text', ref: title, source: 'scene.tsx title', constrainTo: 'safe-area', center: 'frame', centerAxis: 'x'});
  review.register({id: 'end-soon', role: 'text', ref: soon, source: 'scene.tsx soon', constrainTo: 'safe-area'});
  review.register({id: 'end-platforms', role: 'text', ref: platforms, source: 'scene.tsx platforms', constrainTo: 'safe-area'});
  review.register({id: 'end-link', role: 'cta', ref: link, source: 'scene.tsx link', constrainTo: 'safe-area'});
  review.register({id: 'end-note', role: 'text', ref: note, source: 'scene.tsx note', constrainTo: 'safe-area'});
  yield* all(end().opacity(1, 0.5), end().scale(1, 0.8, easeOutCubic));
  yield* end().scale(1.025, 4.0, linear);
});
