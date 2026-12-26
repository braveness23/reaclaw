# Learned — not yet folded into the guide

Dated, generic ReaClaw/REAPER facts discovered during live operation. When
this list passes ~15 bullets, fold them into `docs/AGENT_GUIDE.md` (§5
gotchas / §6 traps / §4 cheat sheet) and clear it. Machine- or user-specific
facts belong in `LOCAL.md` (gitignored), not here.

<!-- append below -->

- 2026-07-12 — `POST /reaper/restart` on Linux does NOT reliably relaunch REAPER
  (the child relaunch didn't survive on the aarch64 rig — REAPER exited and
  stayed down). Treat restart as "expect to relaunch it yourself" and verify
  `GET /health` comes back; don't assume the endpoint brought it back up.
- 2026-07-12 — Right after a REAPER restart, main-thread reads
  (`/state/changes`, `/project/new`) can return `{"code":"TIMEOUT"}` and the
  command queue climbs (`/health` → `status:"degraded"`, `queue_depth` rising).
  On a fresh REAPER that's the **update-check modal** wedging the main thread
  (window title "REAPER New Version Notification"). Recovery: screenshot /
  `wmctrl -l`, `wmctrl -c "REAPER New Version Notification"`, then the queue
  drains and reads return. Prevent it by pre-seeding `[verchk]` in reaper.ini.
- 2026-07-12 — `POST /project/new` can be a silent no-op here (returns
  `{"ok":true}` but tracks/title unchanged). To actually clear a project use
  `POST /project/reset` (blanks in place: 0 tracks, tempo→120) after a
  `POST /project/save` if you want the .rpp preserved on disk.
- 2026-07-12 — Event ring resets on REAPER restart (seq restarts near 0). A
  tail resuming from a stale high `since` filters everything out forever —
  clamp the resume point to the server's current cursor (fixed in
  events-tail.sh).
- 2026-07-12 — On the Windows build (REAPER 7.77/x64, ReaClaw 1.18.0), the
  `estimated_dsp` spectral path of `/analysis/file` AND `/analysis/item`
  returns `"no decodable audio in window"` for WAVs REAPER itself rendered
  (16- and 24-bit both), while the `loudness` measures (REAPER's own decoder)
  work fine on the same file. Workaround: pull the file and do spectral DSP
  yourself. Worth a GitHub issue.
- 2026-07-12 — Reason Rack Plugin (VST3i) over the API: an *empty* rack shows
  2570 placeholder params ("Param 1000"…) and `preset_count: 0`; once a device
  is loaded the params rename to `<patch name>:<param>` (e.g. "808 Bendin
  Kit:Drum 1 Level") — that rename is how you detect "device loaded" without a
  GUI. Loading devices/patches is GUI-only; `TrackFX_Show(tr,fx,3)` floats the
  window for the human. Kong exposes Drum 1-16 Level/Pan/DM Pitch/Decay etc.
  as params, MIDI notes 36-51 = pads 1-16.
- 2026-07-12 — Mapping an unknown drum kit autonomously works well: mute other
  tracks, one MIDI hit per pad 0.5 s apart at the end of the timeline, render
  `bounds:"custom"` around it, classify each window by band energy + decay
  (kick <120 Hz long, closed hat >6 kHz short, 808 cowbell ~845 Hz pure mid,
  toms tonal low-mid ladder, clap 1.5-6 kHz burst).
- 2026-07-12 — **ReaClaw 1.18.0's Windows DLL is not safe to run**: while loaded,
  plain clicks on mute/solo execute their Ctrl variants ("exclusively"), wheel
  zoom dies, FX windows won't open — REAPER's own input handling is corrupted
  in-process (OS modifier state clean, config factory). Removing the DLL fully
  restores normal behavior. Tracked in issue #111 (suspected csurf
  vtable/packing ABI mismatch under MSVC). Until fixed: don't operate Windows
  rigs with the extension loaded longer than needed, and expect GUI weirdness
  for the human while you do.
- 2026-07-12 — Linux control test: the #111 input corruption does NOT occur on
  the Linux build (xdotool-clicked TCP mute behaves normally with ReaClaw
  loaded, even after renders/API bursts) — Windows-specific. Also: `POST
  /render` on Linux leaves REAPER's "Finished in 0:00" window open; it eats GUI
  clicks under its rectangle — close with `wmctrl -c "Finished in"` if a human
  needs the GUI afterwards.
- 2026-07-19 — **`POST /reaper/restart` silently saves the current project to
  its existing path first, before restarting.** If that in-memory project is
  a scratch session built via `/project/reset` on top of a REAL project's
  file path (`/project/reset` blanks tracks in place — it does NOT change
  the path), restarting overwrites the real project file with the scratch
  content. This actually happened: a throwaway drum-beat test session sitting
  under `PostPunkTrailer.rpp`'s path got saved over the real 7-track project
  when a restart was needed to pick up a newly-installed system plugin.
  Recovered via the timestamped `Backups/*.rpp-bak` (confirmed exact match to
  pre-session state: same BPM, track count/names, project length, `dirty:
  false`) — those backups are the safety net, so know where they live before
  you ever call restart. **Rule: before any `/reaper/restart`, check
  `GET /project` → `dirty` and the current path; if the in-memory project
  doesn't match what should legitimately live at that path, `/project/save`
  to somewhere safe (or `/project/reset` again pointed nowhere important)
  first — never let restart's implicit save be the first time you think
  about what's about to hit disk.**
- 2026-07-19 — **Generic technique: cloning opaque VST/VSTi state via
  `/state/chunk`.** For any plugin with proprietary internal state that has
  no structured verb and no useful named-config param (e.g. Reason Rack
  Plugin — a whole Reason rack, device + patch, is one binary blob inside
  the VST3's serialized state), the FX's state still round-trips as plain
  text inside `GET/POST /state/chunk?target=track&index=N` (it's embedded in
  the track's `<FXCHAIN>` block). So: get one instance into the state you
  want (GUI-only, one-time), capture the track chunk, then replay it onto
  other tracks/projects by rewriting just `TRACKID` and each FX's `FXID`
  guid (to avoid ID collisions) before POSTing. Verified live: params
  renamed to the real patch's names and the cloned instance produced
  identical audio output, with zero further GUI interaction. Turns "GUI-only
  forever" into "one human step, then scriptable indefinitely" for any
  black-box plugin.
- 2026-07-18 — Pre-seeding `[verchk]` in `reaper.ini` (the 2026-07-12 fix)
  does NOT fully prevent the "REAPER New Version Notification" modal: it
  stops the *check* from re-firing, but if a real newer version exists the
  one-time "update available" dialog still surfaces on launch even with
  `lastt` already populated. Keep treating a post-launch `/health` showing
  `queue_depth` rising / TIMEOUTs as "assume the modal is up" regardless.
- 2026-07-18 — On a WM-less Xvfb display (no window manager running),
  `wmctrl -l` fails outright (`Cannot get client list properties` —
  `_NET_CLIENT_LIST` needs a WM to set it). `xdotool search --name "<title>"`
  still finds windows fine by title on the same display; use that instead of
  wmctrl for modal-recovery on this class of headless rig.
- 2026-07-15 — `config.json`'s `tls.enabled` field is dead at the transport
  layer: `src/server/server.cpp` always constructs an `httplib::SSLServer`
  regardless of the flag (matches TECH_DECISIONS.md §4 — TLS-always is the
  settled design, so this isn't a bug to silently "fix" by adding an HTTP
  branch, just a misleading unused config key). Don't trust `tls.enabled` when
  reasoning about how to reach the API — it's always `https://`, self-signed
  cert, `-k`/trust-prompt required. `rc` already assumes this (`BASE=https://…`
  hardcoded) and is correct; a raw `curl http://host:port/...` will hang/empty-reply.
- 2026-11-22 — **Probable explanation for the 2026-07-21 `audiodev=` entry:** on Linux, choosing *Dummy Audio* in
  Preferences → Audio → Device made REAPER write `linux_audio_mode=2` to reaper.ini and leave `audiodev=` alone, so
  `linux_audio_mode` (not `audiodev`) looks like the backend selector. Not verified by hand-editing it while REAPER is
  closed — try that before relying on it. Also: with a non-JACK backend REAPER's MIDI devices are ALSA rawmidi
  (`hw:<card>,<dev>`), enabled by bitmasks `midiins`/`midiins_h`, `midiouts`/`midiouts_h`, `midiouts_clock`/`_h`
  (device index ≥ 32 → `_h`, bit index−32); setting them while REAPER was closed worked.
- 2026-07-21 — **REAPER's Linux audio backend (Preferences → Audio → Device
  → "Audio system") cannot be changed by editing `reaper.ini`'s `audiodev=`
  key while REAPER is closed** — the key gets written back to whatever
  value you set, but it has no effect on which backend is actually active
  on next launch; only driving the real Preferences dialog (GUI click or
  automated via `xdotool`) and clicking OK does anything. This is easy to
  get wrong silently: a tool like `pw-jack jack_lsp` can show REAPER's
  ports connected even while it's genuinely still on a *different* backend
  (PulseAudio/ALSA), because under PipeWire every client — regardless of
  which protocol it actually used — shows up in every protocol's view of
  the unified graph. The only trustworthy signals that a backend switch
  actually took: REAPER's own status bar text, and (bonus tell) the master
  track's output label switching from generic `Output 1 / Output 2` to the
  real device name once on JACK/ALSA. Once switched via the GUI, it does
  persist across a `POST /reaper/restart` without repeating the GUI step.
- 2026-07-21 — **`POST /transport/stop` after a recording can hang for the
  full main-thread timeout (~15s) and return `{"code":"TIMEOUT"}`** — cause:
  REAPER's own "Select files to save or delete" modal (Preferences default:
  "Prompt to save/delete/rename new files: on stop" is checked out of the
  box), which pops up over the recorded take and blocks the main thread
  exactly like the verchk/render-finished modals already documented above.
  `GET /health` can still report `status:"ok", queue_depth:0` *while this
  modal is up* — health isn't a reliable "is a modal blocking me" signal
  for this particular case, only the timeout itself and/or a screenshot are.
  Fix: uncheck "on stop" on that dialog once (persists to `reaper.ini` as
  `promptendrec=0`, confirmed durable — unlike `audiodev=`, this key *is*
  read on startup) — after that, `/transport/stop` returns in well under a
  second even with freshly recorded media on the timeline. If a request
  needs to record via the API at all, check/set `promptendrec=0` first
  rather than eating a 15s timeout on the first stop.
- 2026-07-21 — **`xdotool mousemove --window <id> X Y` on the REAPER
  Preferences dialog misclicked, and it's a general trap**: Preferences
  opens as its own top-level X11 window (`xdotool search --name "REAPER
  Preferences"` finds it separately, its own `getwindowgeometry` showed
  screen position `19,210`, not `0,0`), **not** a child of the main REAPER
  window. Targeting `--window <main-reaper-window-id> X Y` interprets X/Y
  as relative to the *main* window's origin, silently landing clicks in
  the wrong place if the dialog's origin differs — cost one accidental
  checkbox toggle ("Auto-start jackd", caught and reverted via screenshot
  diff before it mattered) before switching to plain absolute
  `xdotool mousemove X Y` (no `--window`) using coordinates read straight
  off a full-screen screenshot, which worked correctly every time after.
  Rule going forward: for any REAPER child dialog (Preferences, and
  presumably render/other modals), either resolve *that dialog's own*
  window id and geometry first, or just use absolute screen coordinates —
  never assume a dialog shares the main window's coordinate origin.
  Verify every GUI click with a follow-up screenshot before the next one;
  that's what caught this immediately instead of compounding it.
- 2026-07-21 — Confirmed again, independently of the Snapcast case: raising
  REAPER's Preferences → Audio → Device → Input channels count (4→6) is
  genuinely GUI-only (ReaClaw has no verb for it) and, per the
  `audio-subsystem` skill's LEARNED.md, can auto-connect newly-visible
  hardware capture ports onto whatever REAPER input channels the OS
  session happens to enumerate them onto — including channels already in
  use by an existing patch. Always re-verify the full `jack_lsp -c` output
  after any such channel-count change, not just the new channels.
- 2026-07-21 — **MIDI hardware rec_input encoding (undocumented in
  ReaClaw's own docs, standard REAPER internal encoding)**:
  `rec_input = 4096 + 32*device_index + channel` (channel 0 = all
  channels, 1-16 = specific). `device_index` is **not** discoverable via
  any ReaClaw endpoint — got it via the Lua escape hatch:
  `reaper.GetNumMIDIInputs()` / `reaper.GetMIDIInputName(i, "")` looped and
  written out via `SetProjExtState` (per AGENT_GUIDE §"Scripts" — no
  `ShowConsoleMsg`), then read back via `GET /project/extstate`.
- 2026-07-21 — **A MIDI device plugged in after REAPER launch does not
  appear in `reaper.GetMIDIInputName()` until something forces a
  rescan** — mirrors the audio-device behavior already documented for the
  ProFX. Simply **opening** Preferences → MIDI Inputs (no click needed,
  just navigating to that page) was sufficient to make a freshly-plugged
  M-Audio Oxygen 61 appear at the next device index past whatever was
  already enumerated (here: index 66, right after the existing Saffire/Midi
  Through Midi-Bridge entries) — confirmed by running the Lua enumeration
  script before and after visiting the page, nothing else touched.
- 2026-07-21 — **A MIDI device appearing in `GetMIDIInputName()` (and even
  successfully accepting a `rec_input` value pointing at it) is not enough
  for live signal to actually reach a track** — REAPER Preferences → MIDI
  Inputs has separate per-device **Input**/**All**/**Control** enable
  checkboxes (self-described in the dialog's own status-bar hint: "MIDI
  input devices may be enabled for track inputs or for control messages
  ... or both"), independent of the device being detected/present. A
  freshly-detected device's **Input** checkbox starts unchecked — the
  track's input-source label reads a red "not connected" until you check
  it (use the dialog's **Filter** box, e.g. type the device name, rather
  than scrolling — this device list runs past 60 virtual placeholder slots
  before real hardware appears). After checking Input, the same track's
  label immediately turns clean/non-red. This has no ReaClaw verb — GUI
  Preferences only, same class as the audio-channel-count setting.
- 2026-07-21 — **The "Radio In"/Snapcast track's input-label showing red
  "not connected" is at least partly cosmetic UI staleness, not always a
  real routing break**: cross-checked against `pw-jack jack_lsp -c` ground
  truth multiple times this session and the actual JACK connection was
  intact even while the REAPER label showed red. Visiting Preferences →
  MIDI Inputs specifically seems to trigger this label to redraw/refresh
  for unrelated (audio) tracks too. **Always confirm with `jack_lsp -c`
  before assuming a red "not connected" label means the patch actually
  dropped** — screenshot the REAPER UI as a secondary check, not primary.
- 2026-07-21 — REAPER's built-in JS effects ("the enormous [built-in FX]
  collection") live under `<resource-dir>/Effects/` (`~/.config/REAPER/
  Effects` here) — 225 files across ~20 folders (`loser`, `remaincalm_org`,
  `Liteon`, `schwa`, `synthesis`, `waveshapers`, etc.) at last count. Find a
  plugin's exact `TrackFX_AddByName`-resolvable string via its `desc:` line
  inside the file (`grep -n "desc:" <file>`) — first `desc:` line is the
  primary name; call it as `"JS: <desc>"` (confirmed working:
  `"JS: Paranoia Mangler"` from `Effects/remaincalm_org/paranoia_mangler`
  resolved first try). `remaincalm_org` (Paranoia Mangler, Avocado Ducking
  Glitch Generator) and `Liteon/ringmodulator` are good picks when asked
  for something "crazy"/unhinged specifically. CLAP synths installed at
  `~/studio/plugins/linux-aarch64/`: **Cardinal Synth (DISTRHO)** — a full
  VCV-Rack-based modular synth — resolves via that exact name and,
  confirmed live (fed a MIDI note via a test item, checked
  `GET /state/meters` during playback, peak_hold_db -1.5), its **default
  patch is NOT a blank rack — it produces sound immediately** without any
  manual VCV patching. Good default "crazy synth" pick.
- 2026-07-26 — **Dexed (DX7 FM synth) has no prebuilt Linux ARM64 release** —
  upstream (`asb2m10/dexed`) only ships `x86_64-linux` in its `lnx.zip`
  releases/nightlies, confirmed by `file`-checking the extracted `.so`/CLAP.
  Built from source instead: `git clone --recursive
  https://github.com/asb2m10/dexed.git`, apt deps per their wiki (`libx11-dev
  libcurl4-gnutls-dev libfreetype6-dev libasound2-dev libxinerama-dev
  libjack-jackd2-dev libxcursor-dev libxrandr-dev` — on Ubuntu 24.04
  `libfreetype-dev` is already present under a renamed package and
  `libcurl4-gnutls-dev` needed installing), then `cmake ..` +
  `cmake --build .` from a `build/` dir (~15 min on this Pi's 4 cores,
  `-j2` to stay under memory pressure during JUCE's LTO link step). Default
  CMake config builds Standalone + VST3 + CLAP (no LV2 target exists in this
  repo). The VST3 auto-installs to `~/.vst3/Dexed.vst3` as a real directory
  (not a symlink) and the CLAP auto-installs straight into
  `~/studio/plugins/linux-aarch64/Dexed.clap` (via the `~/.clap` symlink) —
  moved the VST3 into `~/studio/plugins/linux-aarch64/vst3/` and symlinked
  it from `~/.vst3/` by hand to match the sfizz/Cardinal convention. Both
  formats resolve via `TrackFX_AddByName` immediately, no REAPER
  restart/rescan needed since REAPER was (re)launched after the files
  landed: `"Dexed"` or `"Dexed (Digital Suburban)"` → VST3i, `"CLAP: Dexed"`
  → CLAPi; both show the same display name `Dexed (Digital Suburban)` once
  loaded.
- 2026-07-26 — **`POST /render` with `format:"mp3"` reliably wedges REAPER's
  main thread** on this rig (REAPER v7.78 Linux aarch64) via a stuck "Invalid
  render format!" modal — confirmed the hand-crafted MP3 codec blob in
  `src/handlers/render.cpp` (`mp3_render_format()`, type discriminator
  `0x00020000`) is what triggers it: switching only `format` to `"wav"` (same
  bounds/track/everything else) rendered instantly and correctly, so it's the
  MP3 blob layout, not render-in-general. **Recovery**: the dialog reappears
  on every subsequent render attempt (ReaClaw's own restore-step writes the
  project's original RENDER_FORMAT back, and if that happened to already be
  stale/foreign — this project's was — restoring it doesn't fix anything);
  dismissing it needs a real display + `xdotool` click (its "OK" button, no
  WM so `wmctrl`/`--window`-targeted `xdotool key` don't reach it — had to
  screenshot, find the button's on-screen pixel coords, `xdotool mousemove
  X Y click 1`). **Practical workaround**: render `format:"wav"` via the API
  (works fine) then `ffmpeg -i out.wav -codec:a libmp3lame -b:a 192k
  out.mp3` locally — gets the exact same result the user wants without
  touching the broken codepath. Likely worth a GitHub issue against
  `mp3_render_format()` rather than re-discovering this per session.
- 2026-07-26 — **`launch-local.sh`'s Xvfb-missing check is a warning only,
  not a fix** — if Xvfb isn't already running on `:3`, REAPER still launches
  against that dead display and comes up *just* healthy enough to answer
  read-only ReaClaw `GET`s (state is cached), while every mutating call
  silently times out because the main thread is stuck trying to open a
  window against a display that doesn't exist. Symptom looks identical to
  the render-modal wedge above (writes hang, reads work) — check `ls
  /tmp/.X11-unix/` for the target display's socket *before* trusting a
  "ReaClaw up" warmup result on this rig. Fix: `Xvfb :3 -screen 0
  1280x800x24 &` before `launch-local.sh`, or just kill+relaunch after
  starting Xvfb — a REAPER process already running against a phantom
  display cannot be rescued by starting Xvfb after the fact (it already
  opened its connection attempt at launch).

## 2026-08-13 — screenshot call wedged ReaClaw; another agent's raw `xvfb-run -a` restart recovered it where the documented recipe might not have

Another agent on the same host, using this skill, hit `GET
/screenshot?target=arrange&width=800`, got an empty reply, then ReaClaw
stopped answering entirely. Almost certainly the phantom-display wedge
documented above (2026-07-26 entry) — the REAPER process for this session
had in fact been launched via `launch-local.sh` with the "Xvfb :3 not
running" warning printed and ignored, so simple state reads kept working
while the first call needing real rendering (a screenshot) hung/emptied.

That agent's own recovery attempt didn't use `launch-local.sh`/`pw-jack` — it
came back as plain `xvfb-run -a .../reaper -nosplash <project>`. Unlike
`launch-local.sh`'s headless path, which assumes `:3` already has a running
Xvfb and just points `DISPLAY` at it, `xvfb-run -a` provisions its **own**
throwaway X server per invocation — so it sidestepped the exact
"Xvfb-missing" precondition that causes the wedge in the first place, and
the screenshot endpoint worked cleanly afterward (200, ~418KB PNG). Audio
backend not reverified after this restart (see 2026-07-21 JACK-vs-Pulse
entry above) — don't assume it survived a restart that didn't go through
`pw-jack`.

Actionable: consider making `launch-local.sh` start its own Xvfb on `:3`
(or delegate to `xvfb-run -a`) instead of just warning when it's missing —
the warning-only behavior is the root cause of both this incident and the
2026-07-26 one it's the same failure mode as.

- 2026-09-06 — **GUI automation on the real desktop (`:0`, Xfwm4, no
  compositor) is flaky in ways the headless Xvfb path isn't — budget for
  retries, don't trust the first click.** Debugging a MIDI-input issue
  required driving Preferences → MIDI Inputs by hand (no ReaClaw verb).
  Observed: (1) `xdotool key --window <id> ctrl+p` sent to the REAPER main
  window was silently swallowed — no menu, no error — even though
  `getactivewindow` confirmed that window had focus; switching to a plain
  `xdotool key ctrl+p` (real XTest event, no `--window`) still didn't open
  Preferences either, so the shortcut path was abandoned in favor of driving
  the actual menu. (2) A single `xdotool click 1` on a menu bar item /
  tree item / list checkbox frequently did nothing viewable in an
  immediately-following screenshot — the fix that worked consistently was
  `mousemove` → `sleep 0.2` → `mousedown 1` → `sleep 0.15` → `mouseup 1` →
  `sleep 0.4+` before screenshotting, i.e. give both the input and the
  repaint real wall-clock time. Even then, one Options-menu click and one
  Preferences-page click needed a second identical attempt before the UI
  visibly reacted — first attempts are not reliable evidence of a wrong
  coordinate. (3) A genuinely wrong click coordinate silently closed the
  Preferences dialog with no visible cause in the next screenshot (traced
  after the fact to reusing a crop-relative pixel offset as if it were an
  absolute screen coordinate — always add the crop's own offset back in).
  Practical recipe going forward: compute click targets from a screenshot
  *cropped with known absolute offset* (never eyeball off the scaled/resized
  display image), click with explicit mousedown/sleep/mouseup, re-screenshot
  and visually confirm the expected UI change before proceeding to the next
  step, and don't conclude a coordinate is wrong until it's failed twice.
- 2026-09-06 — **MIDI input diagnosis pattern, confirmed end-to-end**: a
  track's `rec_input` (from `GET /state/tracks`) can correctly point at a
  device (decode via `4096 + 32*device_index + channel`) while the device
  still never reaches the track, because Preferences → MIDI Inputs' per-device
  **Input** checkbox (bitmask `midiins`/`midiins_h` in `reaper.ini`, one bit
  per device index) is a separate gate REAPER defaults to unchecked for
  newly-seen hardware (per the 2026-07-21 entry above) — `rec_input` alone is
  not sufficient evidence MIDI can actually arrive. Full diagnostic chain
  that needs no GUI until the fix itself: `GET /state/tracks` for
  `rec_input` → decode device_index → Lua `GetNumMIDIInputs`/
  `GetMIDIInputName` (via `SetProjExtState`, read back with
  `GET /project/extstate`) to confirm the device enumerates and get its
  name → grep `reaper.ini` for `midiins=`/`midiins_h=` and check whether that
  device's bit is set. If the bit is 0, the GUI checkbox is the only fix
  (see the automation-flakiness entry above for how to actually click it
  reliably) — confirm the fix by re-grepping `midiins` for the bit and, if a
  screen is available, checking the track's input label switched from a red
  "MIDI (not connected)" to a plain "MIDI: <device name>".
- 2026-09-07 — **Clicking sfizz's "No file" text opens a native `zenity`
  file-load dialog** — but it doesn't always show up in the very next
  screenshot (render lag), so a mutating call issued right after looks like
  a plain timeout (`Main thread timeout`) rather than an obvious modal-wedge
  symptom. Same recovery as the documented render-modal trap: screenshot
  again, `xdotool search --name ""` to enumerate windows and confirm
  `zenity` / `Load SFZ file` is actually there, then either dismiss it or
  drive it directly — GTK file choosers accept `ctrl+l` to open a location
  bar, then `xdotool type` the absolute path + `Return` to load without
  navigating the tree. Queued mutating calls (a `DELETE /state/tracks/{i}`
  in this case) execute once the modal clears — they aren't lost, just
  blocked, so retrying them after unwedging is unnecessary if they already
  queued once.
- 2026-09-06 — **Surge XT's patch/preset browser is invisible to
  `GET/POST /state/tracks/{i}/fx/{slot}/preset`** — freshly added, it reports
  `preset_count:0` even with hundreds of `.fxp` files sitting in
  `~/Documents/Surge XT/Patches/` (verified after dropping a 203-patch
  community pack there). Surge keeps its own internal patch database
  (Factory/Third Party/User categories) separate from the host program-list
  interface CLAP/VST3 hosts normally use for preset cycling, so there is no
  structured-verb way to select a Surge patch — the only path is driving its
  own GUI patch browser. Recipe: `POST /execute/script
  {"script":"reaper.TrackFX_Show(reaper.GetTrack(0,<track>), <slot>, 3)"}`
  floats the plugin window (slot is the *raw* chain index, ghost-EQ-at-0
  included — same indexing `/fx` already uses, no translation needed); click
  the small magnifying-glass icon near the top-left of the plugin (Patch
  Browser search field, ~15px right of the panel's left edge, same row as
  "Patch Browser" label) to pop the full Factory/Third-Party/User categorized
  patch list; newly-installed user content shows up immediately (no explicit
  rescan step needed after a fresh REAPER launch) under whatever category
  folder name matches Surge's built-in category set (e.g. a pack's `Leads/`
  folder lands under the existing "Leads" category, User Patches column).
  Click a patch name to load it; the plugin's top status line updates
  (`Category: <name>` / patch name / `By: <author>`) and every panel
  (filter, FX insert, oscillator, LFO shapes) visibly repopulates — that's
  the confirmation signal, no dedicated "did it load" verb exists.
- 2026-09-06 — **`GET /screenshot?window=<title>` failed to match a live
  window even with the exact title from `xdotool search --name ... getwindowname`
  and correct percent-encoding** (`NOT_FOUND` every time) for a CLAP FX
  title containing colons/quotes/brackets (`CLAPi: Surge XT (Surge Synth
  Team) - Track 1 "Surge XT Test" [2/2]`). Didn't dig further into whether
  it's a quoting bug in the `window=` param parsing or something else —
  `target=screen` (full-display capture, then crop/read as needed) worked
  first try and is the reliable fallback whenever a `window=` match on a
  plugin-generated title comes back NOT_FOUND.
- 2026-09-06 — **launch-local.sh's SSH-vs-local ancestry detection classified
  an agent-driven shell as "SSH"** (headless `:3` path) even
  though `loginctl`/`who` showed a genuine local XFCE session on `tty7`/
  `seat0` at the same time — consistent with LOCAL.md's existing warning not
  to trust env vars, but worth noting the ancestry walk itself can land on
  the headless branch for an agent shell even during a nominally-local
  session. Hit the documented 2026-07-26 phantom-display wedge as a result
  (Xvfb :3 not running, REAPER launched against it anyway, reads worked,
  nothing rendered) — fix was exactly as documented: `pkill` the wedged
  REAPER, start `Xvfb :3 -screen 0 1280x800x24 &` for real, relaunch. No new
  fact here beyond confirming the existing entries are still accurate.
- 2026-09-18 — **Hit the Xvfb-missing phantom-display wedge a third time**
  (see 2026-07-26 and 2026-08-13 entries) — `launch-local.sh` printed its
  warning and launched anyway, `GET /state` worked, `POST /state/tracks`
  (create) hung to `Main thread timeout`. Since this is now a recurring
  failure mode with the fix already known, stopped treating it as a one-off
  workaround and **fixed `launch-local.sh` itself**: it now checks
  `xdpyinfo -display :3` and, if `:3` isn't up, starts `Xvfb :3 -screen 0
  1280x800x24 -nolisten tcp` itself and polls up to ~4s before launching
  REAPER, instead of just warning and proceeding. Recovery from an
  already-wedged instance is unchanged (`pkill` REAPER, ensure `:3` is real,
  relaunch) — this only prevents hitting the wedge on a fresh launch via
  this script.
- 2026-09-18 — **Plugin-path symlinks under `~/.vst3`/`~/.clap`/`~/.lv2`
  don't survive a `~/studio` reorg and fail silently (dangling symlink,
  plugin just vanishes from the FX browser — no error anywhere).** The NAS
  migration (`~/studio` → NFS mount) reorganized the Linux-native
  plugin tree from a flat `~/studio/plugins/linux-aarch64/{vst3,lv2,*.clap}`
  layout into `~/studio/Library/Plugins/{VST3,CLAP,LV2}/Linux/Instruments/
  <Vendor>/<Plugin>.<ext>`, orphaning every symlink pointed at the old
  paths (`~/.vst3/Dexed.vst3`, `~/.vst3/sfizz.vst3`, `~/.lv2/sfizz.lv2` all
  dangling; `~/.clap` — a whole-directory symlink, unlike the per-file
  pattern in `.vst3`/`.lv2` — still resolved but pointed at a frozen local
  backup copy instead of the live tree). Fixed by repointing each symlink
  at the new location and normalizing `~/.clap` to match the `.vst3`/`.lv2`
  convention (a real directory with one symlink per bundle:
  `~/.clap/Dexed.clap`, `~/.clap/Cardinal.clap`, `~/.clap/sforzando.clap`)
  rather than one directory-symlink two levels deep — avoids relying on
  CLAP-path recursion depth being unverified. Also found `sforzando`
  (Plogue, VST3+CLAP, real aarch64 build) present in the pre-migration
  local backup but never carried into the new NAS layout — copied it in
  under `Library/Plugins/{VST3,CLAP}/Linux/Instruments/Plogue (sforzando)/`
  and linked it. Verified all 7 (Dexed VST3i+CLAPi, sfizz VST3i+LV2i,
  Cardinal Synth/FX CLAPi/CLAP, sforzando CLAPi) resolve via
  `TrackFX_AddByName` after a fresh REAPER launch — full names: `"Dexed
  (Digital Suburban)"`, `"CLAP: Dexed"`, `"sfizz (SFZTools)"`, `"LV2:
  sfizz"`, `"CLAP: Cardinal Synth (DISTRHO)"`, `"CLAP: Cardinal FX
  (DISTRHO)"`, `"CLAP: sforzando"`. **Takeaway: any future `~/studio`
  reorg needs the same symlink audit** — nothing surfaces the breakage
  short of manually checking `[ -e ~/.vst3/X ]` or noticing a plugin
  missing from the FX browser.
- 2026-09-23 — **REAPER on Windows ships with no LV2 path** (`lv2path_win64` absent
  from reaper.ini), so Linux projects using `LV2i:` plugins load as offline
  placeholders (3 params: Bypass/Wet/Delta) even when the plugin is installed in
  `C:\Program Files\Common Files\LV2`. Setting the ini key before launch was NOT
  enough: nothing LV2 was enumerated and no `reaper-lv2plugins*.ini` cache was
  written. A rescan from Preferences → Plug-ins → LV2 is needed. No main-section
  action rescans plugins, so this needs a human click.
- 2026-09-24 — **`POST /project/new`'s silent-no-op bug (previously only confirmed
  on the Linux rig, 2026-07-12 entry) reproduces on the Windows build too**
  (ReaClaw 1.18.1, REAPER 7.80/x64): returned `{"ok":true}`, `change_count`
  unchanged, `track_count` unchanged (26 tracks stayed). `POST /project/reset`
  (with `discard_changes:true`) is the one that actually works cross-platform —
  confirmed by `track_count:0`, `bpm:120`, `markers:0` in the response and a
  follow-up `/state` read. Treat `/project/new` as unreliable everywhere, not
  just Linux; always verify with a `/state`/`/project` re-read regardless of
  platform, and reach for `/project/reset` first if `/project/new` doesn't
  visibly change anything.
- 2026-09-24 — **`GET /project`'s `dirty` flag can read `true` even immediately
  after a confirmed-successful `POST /project/save`** on the Windows rig — the
  save genuinely wrote to disk (verified independently via the `.rpp`'s mtime
  on the NAS share landing at the exact save time), but `dirty` stayed `true`
  through a 1.5 s wait (past the documented 1 s state-cache window) and a
  `GET /state/changes` re-read. Don't trust `dirty:true` alone as "changes
  weren't saved" on this box — cross-check the actual file mtime (or NAS-mounted
  path from Linux) before concluding a save didn't take, especially before
  discarding anything based on it.
- 2026-09-24 — **`POST /project/new`/`/project/reset` with `discard_changes:true`
  can pop REAPER's real "Save changes?" GUI dialog and block the main thread
  on it even with the flag set** — one call returned `{"code":"TIMEOUT","error":
  "Main thread timeout"}` after the full ~20s `rc` client timeout, with
  `change_count` unchanged afterward (confirming nothing happened server-side,
  not a partial write). Resolved only because the human was at the physical
  Windows console and clicked "OK" on the dialog that popped up — there is no
  documented GUI-automation path for dismissing this on Windows (see the
  no-`/screenshot`/no-`xdotool` note in LOCAL.md). Once dismissed, a plain
  retry of the same call succeeded normally. **Rule: `discard_changes:true`
  is not a guarantee the dialog is suppressed on every REAPER build/config —
  if the call times out, don't assume a wedge requiring recovery tooling;
  first ask the human at the keyboard to check for a visible dialog, then
  retry the identical call once it's dismissed.**
- 2026-09-24 — **`GET /state`'s `project.name`/`project.path` fields showed a
  `Media` subfolder path (`...\<Project Folder>\Media`, name `"Media"`)
  instead of the actual `.rpp` file/name**, both before and after a
  `/project/reset` — persisted across the reset (still showing the *old*
  project's Media subfolder even once the project was blanked to 0 tracks).
  Likely reflects some other internal path (last-imported-media dir?) rather
  than the real project file; `GET /project/save`'s response `path` field is
  the trustworthy one for the actual `.rpp` location. Don't use `/state`'s
  `project.name`/`path` to verify a new project's identity — didn't get to
  the bottom of what it actually tracks, worth digging into if it matters for
  a future task.
- 2026-09-26 — **Start a fresh project without `/project/reset`-ing the open one in place**
  (avoids the restart/autosave-overwrites-the-real-.rpp trap above): hand-write a minimal
  `.rpp` in a new folder (`<REAPER_PROJECT 0.1 "7.78" 0` / `TEMPO 90 4 4` /
  `RECORD_PATH "Media" ""` / `>`) and `POST /project/open` it — then confirm via the
  `/project/save` response path. `POST /state/items` create accepts `length` and a
  `take:{playrate,preserve_pitch}` directly, so tempo-locking loops is one batch call.
- 2026-09-26 — **No ReaClaw verb for master-track FX** (tracks endpoints are 0-based user
  tracks only). Workaround: `/execute/script` with
  `reaper.TrackFX_AddByName(reaper.GetMasterTrack(0),"ReaLimit",false,-1)` +
  `TrackFX_SetParamNormalized`. ReaLimit threshold normalized 0.8333 = 0 dB, ~72 dB span
  (0.7778 ≈ -4 dB); ceiling 0.95 ≈ -1.2 dB.
- 2026-09-30 — **TONE3000 (NAM amp/IR player) v0.0.9 on aarch64 Linux**: after a
  REAPER restart (startup scan; no action/API rescans) it resolves via
  `POST /state/tracks/{i}/fx {"name":"TONE3000"}` → `VST3: TONE3000 (TONE3000)`;
  CLAP id `com.tone3000.plugin`. Its WebKitGTK UI renders fine on headless Xvfb
  `:3` (`TrackFX_Show(tr,slot,3)`, ~6 s to paint). Installed under
  `~/studio/Library/Plugins/{VST3,CLAP,LV2}/Linux/Effects/TONE3000/`.
- 2026-09-30 — **TONE3000 presets are fully API-drivable.** Param 36 `Program`
  selects factory presets at `value = n/127` (n=0..6: Ampeg Bass Drive, Bogner
  Fullstack, Dumble Spread, Marshall Bluesbreaker, Matchless Crunch, Stereo
  Crunch Verb, Stereo Fuzz; 7+ empty). Each `.t3kpreset` embeds its NAM
  captures + cab IRs + EQ, so a program change really loads models/IRs, and the
  plugin UI follows (preset name, chain artwork, knobs). Other useful params:
  0 inputLevel, 1-3 toneBass/Mid/Treble (0-10 = value×10), 4 outputLevel,
  5 gateThreshold, 9 gateEnabled, 12 spreadEnabled, 19 alignEnabled,
  33 osEnabled, 34 osFactor (1.0 = 8x). Set Program in one call, wait ~3 s,
  then tweak params in a second call (preset load overwrites them). Loading a
  *new* capture/IR is GUI-only: an empty "+" slot opens an online "Select
  Tone" browser (tone3000.com catalog) — no host-side path.
- 2026-10-31 — **Imported MIDI items replay themselves.** `POST /state/items
  {"file": "x.mid"}` imports the MIDI into the project, REAPER trims the source
  to its last note (End-of-Track padding is ignored), and the item has
  `LOOP 1` by default. Make the item longer than a part that ends early (e.g. a
  16-bar item for a part that stops at bar 6), and the part **repeats**: bar-5
  pizzicato came back in bar 10. Fix: set `LOOP 0` in the item chunk via
  `/state/chunk?target=item` (there is no structured loop field). Also: the
  create path sets item length from `GetMediaSourceLength`, which is in
  **beats** for MIDI (`length_is_beats: true`), but writes it as **seconds**,
  so pass `length` explicitly (`src/handlers/items.cpp`, create branch).
- 2026-10-31 — **A malformed/unreadable file on item create = silent empty
  item**, with only an `empty_item` info hint and no error. Check `source` in
  the response before trusting it.
- 2026-10-31 — **`rc` has `curl --max-time 20`.** A synchronous `POST /render`
  longer than 20 s returns *empty output* while REAPER keeps rendering (file
  finishes fine). For anything over ~15 s of audio use `"async": true` and
  poll `GET /render/jobs/{id}`.
- 2026-10-31 — **`POST /project/open {"discard_changes": true}` can still raise
  REAPER's own "Save project X before closing?" modal** (seen right after a
  restart, with the auto-reopened project modified) → main-thread timeout.
  Recovery: screenshot, `xdotool` click "No".
- 2026-10-31 — **`POST /reaper/restart` reopens REAPER's *last-opened* project**,
  not the one you just saved, and the first `GET /state` can come back while
  that load is still in progress (`track_count: 0`). Wait for the real project,
  then `/project/open` yours before mutating anything.
- 2026-10-31 — **Adding an instrument by a name that won't load fails
  silently**: `POST /state/tracks {"create":[{"instrument":"..."}]}` returns
  the track with only the ghost ReaEQ (no error/hint); `POST /state/tracks/N/fx`
  says `FX not found` even when the plugin *is* known but its binary failed
  to load (see LOCAL: NAS plugins before mount). Adding by bundle filename
  (`"sfizz.vst3"`) created a broken, nameless `VST3: ` FX instead of erroring.
- 2026-10-31 — **sfizz (LV2) instrument patch is plain text in the track chunk**:
  `P http://sfztools.github.io/sfizz:sfzfile "<abs path>" 1` inside `<STATE>`.
  Add `LV2: sfizz`, read the track chunk, swap that path, POST it back — loads
  any .sfz with no GUI (never click sfizz's "No file" label: zenity modal).
- 2026-11-01 — **Leftover dialogs hang File: Quit.** An async `/render` leaves
  REAPER's "Finished in X" render window open; a later action 40004 (quit)
  then sticks at "Unloading track N" with 0% CPU, and a modified project's
  "Save before closing?" prompt blocks it too. Close render windows after
  async renders; when quitting, answer the save prompt (xdotool) and, if it
  still hangs, kill the process once the project is known to be saved.
- 2026-11-01 — **`GetSet_ArrangeView2` ignores a negative start time** (the
  view doesn't move at all). Start views at ≥ 0.
- 2026-11-01 — **Screen-recorded trailers: shoot several fixed-layout takes and
  cut in post** instead of one take with live camera moves. Sync each take
  with ffmpeg's x11grab `start:` wall-clock (in its log) + `GET /transport`
  polled every ~0.15 s (median of epoch − position = music t0; spread was
  0.02–0.18 s). Use the offline render as the soundtrack. Start each take
  with loop+repeat from ~3 s before the end so the transport is already
  rolling when it wraps to 0 (cold play-from-0 has a startup lag).
- 2026-11-04 — **LSP Impulse Reverb (CLAP) can load an IR headlessly**: add `Impulse Reverb Stereo (LSP CLAP)`, `GET /state/chunk?target=track`, base64-decode its `<STATE` blob (LSP KVT: `len,key,type,value`; strings are `s`+1-byte length+chars, floats LE), set `ifn0`/`ifn1` (true-stereo L/R IR files; copy the IR files into the project's own `IR/` folder and point at those; a ~95-char path is fine, the string just needs its 1-byte length prefix right), re-encode, `POST /state/chunk`. Set Dry (param 2) to 0 via REST for a pure-wet bus. Bricasti IRs are very hot: bus fader ≈ -26 dB gave wet ≈ -12 dB under the dry orchestra. **Never unload it in a live session** (closing the project / deleting its track spun REAPER's main thread at 100% CPU: kill -9, set `lastproject` in reaper.ini, relaunch); opening a saved project that contains it is fine.
- 2026-11-04 — ReaEQ added to an instrument track sits at slot 0 *before* the sampler and filters silence; move it after (`TrackFX_CopyToTrack(tr,0,tr,2,true)`) before configuring.
- 2026-11-11: A fresh `launch-local.sh` on `:0` can still show the REAPER update-check ("REAPER x.y is available") dialog even though `[verchk]` exists in reaper.ini; it wedges the main thread so every call 408s, including `/analysis/file` ("Analysis timed out"). Screenshot, click Close (`DISPLAY=:0 xdotool mousemove 873 623 click 1`); queued commands then run. Also: `/analysis/file/visualize` only analyzes the first 120 s (`window.truncated`); `/analysis/file` takes ~6 s for a 5-min MP3.
- 2026-11-11 — **Tempo probe never finds `bpm-tag` (ReaClaw bug, root-caused):** `detect_tempo_external()` calls `have_binary()` → `run_capture({"which",name}, nullptr)`; with no output buffer the pipe's read end is closed immediately, so `which` gets SIGPIPE writing the path and exits 1 → "not found" even when installed (strace on REAPER shows it). `/capabilities` `key_tempo_detector` uses a PATH scan and says true. Fix: drain/redirect child output when `out==nullptr`, or reuse `binary_on_path()`. Also `bpm-tag` decodes via sox → install `libsox-fmt-mp3` or MP3s yield a bogus 146.0; `bpm` itself wants mono float32 @44.1k on stdin and defaults to 84–146 BPM (a 67 BPM track reads 133.8; use `-m 50 -x 100`).
- 2026-11-11 — **MIDI take resolution is 960 PPQ/quarter**, not the 480 `docs/API.md` states for `POST /state/items/{i}/midi`; check `start_time` on the read-back before trusting PPQ math.
- 2026-11-11 — **No REST verb creates an empty MIDI item**: `CreateNewMIDIItemInProj(tr, t0, t1, false)` via `/execute/script`, then `POST /state/items/{i}/midi`. Track timebase has no REST field (`POST /state/tracks/N {"timebase":..}` is silently ignored): use `C_BEATATTACHMODE` via script — **mode 1 time-stretches audio when tempo changes (item 296.9 s → 532.7 s); use 2 (position only)**, and re-set item position after a tempo change because beat-attached items move.
- 2026-11-11 — **Snap an item's downbeat to the grid with REAPER's own tools**: set `D_SNAPOFFSET` to the hit, set project grid to 1 bar (`GetSetProjectGrid(0,true,1.0,0,0)`), select the item, run action **41184** "Item: Snap items to nearest snap point". Transient positions: `42028` calculate transient guides + repeated `40375` "move cursor to next transient", read `GetCursorPosition()`. Keep hits that recur at the same bar position in every bar; the rest is other instruments.
- 2026-11-11 — **Isolate a track for checking**: mute the others, `POST /render` `bounds:"custom"` to a fresh `.wav`, then `/analysis/file` (+`/visualize` PNG, which you can Read). Loudness-match a replacement by comparing `lufs_i` over the same window. `/analysis/file/visualize` waveform zooms to ~1 ms/px — enough to read an onset to ±1 ms.
- 2026-11-11 — **sfizz instrument recipe & traps** (see also 2026-10-31): SFZ via `/execute/script` — build the Lua string with `\n` escapes inside the Lua source; piping a bash `\n` string wrote literal backslash-n and sfizz reported 0 regions (read params 14 "Number of regions" / 15 "Number of samples" via `raw`, `formatted` is empty; silent offline render is the symptom). Re-POSTing the chunk forces a reload. sfizz LV2 re-writes its default `tuningfile` as an absolute bundle path on every save — copy `DefaultScale.scl` into `<project>/Media/` and point at it so the `.RPP` stays portable (Windows said "could not be found"). Verify with `grep -c "$HOME" <project>.RPP` == 0 and clear scratch `SetProjExtState` sections before the final save.
- 2026-11-11 — **`reaper -new`** starts a blank project (`-newproject` is not a flag: REAPER prints usage and exits, ReaClaw never comes up). `launch-local.sh` now forwards its arguments. REAPER's flag list: `reaper -h`.
- 2026-11-11 — **Volume fade on an instrument track**: use the track volume envelope (select track, action `40406` to create/show it, then `InsertEnvelopePoint` with `ScaleToEnvelopeMode`), not an item fade. Closing a project tab (`40860`) with big sampler instances can hang on "Unloading track N" — kill REAPER only once the project is saved.
- 2026-11-12 — **sfizz diagnostics: read `/tmp/reaper-launch.log`, not the params.** sfizz prints `Parse error in "x.sfz" at line N`, `Number of regions: N` and `Error while restoring the file` there; params 14/15 ("Number of regions/samples") read stale (0) even when the render proves 32 regions loaded. A silent offline render of the instrument track + a parse error line = bad SFZ. Writing an SFZ through `/execute/script`: the Lua string needs real `\n` escapes; from a **quoted** heredoc (`<<'EOF'`) use `"\\n".join(lines)` in Python (one backslash in the output). Double-escaping writes literal `\n` text (sfizz: "Expected opcode name" at line 1). After writing, check the byte after the first line is `0a` and count real newlines. Cost me the same bug twice.
- 2026-11-12 — **REX-style slice instrument recipe**: detect hits (REAPER transient guides via `42028` + `40375`, kept only where the loudness envelope also jumps ≥4 dB — `/analysis/item/N/visualize?type=waveform&image=none` gives 32 peak points per window, ~8 ms at 0.25 s windows), keep **every** hit across the whole phrase (filtering to "positions that recur every bar" erased a 4-bar pattern), render each hit→next hit with `/render` `bounds:"custom"` to `Media/slices/slice_NN.wav`, one SFZ region per slice (`key=36+k`), `group=1 off_by=1 off_mode=fast` so a new hit chokes the previous slice (slices are whole-mix, so overlaps stack), write notes with `start_time` (project seconds) to avoid PPQ math or 960-PPQ `start_ppq` (240 = one 16th). A reconstruction in original order matched the source's LUFS and peak to 0.01 dB. Copy an instrument to a new track with `POST /state/tracks/N/fx/S/copy {"to_track":M,"to_slot":-1}`, then re-apply that track's chunk after any SFZ rewrite.
- 2026-11-12 — **ReaDelay param scales (measured, ReaDelay (Cockos) on REAPER 7.8x): `1: Length (musical)` raw = (note length as a fraction of a whole note) ÷ 32** — formatted text counts eighth-notes (`"3.00 8N"` = dotted quarter = raw 0.01171875; default `2.00 8N` = a quarter). Verified by rendering with the delay on and bypassed and cross-correlating the difference: echo lag 0.6729 s = dotted quarter at 133.752 BPM. This contradicts the `docs/AGENT_GUIDE.md` §6 line "musical length is the note fraction directly (0.0625 = 1/16)" — measure before trusting either. **The dB readouts (`formatted`) for Wet/Dry/Feedback/Volume are wrong (they show 20·log10 of the normalized value); `raw` is the real linear amplitude and normalized = raw/2** (Wet norm 0.25 = raw 0.5 = −6 dB, shown as "−12 dB"). Param 0 `Wet` is the plugin wet; param 13 `Wet` (100%) is the container's — leave it. Param 12 = Bypass (1.0 bypasses). Add as a track FX with `POST /state/tracks/N/fx {"name":"ReaDelay"}` (slot comes after the instrument; slot 0 is the ghost ReaEQ). Same A/B-render + FFT cross-correlation trick works to measure any delay/echo time.
- 2026-12-15 — **Verify an sfizz velocity crossfade numerically.** Use `POST /state/items {"create":[{"track":0,"position":0,"length":10,"midi":true}]}` (empty MIDI item), then notes at several velocities with `start_time`, then an offline render. For each note, least-squares fit the rendered segment against the source samples (resampled to the render rate, ±40-sample lag search). The fitted gains show exactly which layer sounds at each velocity (residual ≈ 0 when the mapping is right). SFZ `xfout_lovel/xfout_hivel` on the soft region + `xfin_lovel/xfin_hivel` on the hard one, `xf_velcurve=power`, worked as specified in sfizz LV2. Quote sfzfile paths that contain spaces in the chunk (`P ...:sfzfile "/path with spaces.sfz" 1`); `default_path` with spaces worked unquoted.
- 2026-12-15 — **Diagnose "MIDI input isn't working" in this order:** (1) Lua `reaper.MIDI_GetRecentInputEvent(i)` (returns `retval, buf, ts, devIdx`; write the results out via SetProjExtState) shows whether REAPER receives anything and from which device index. (2) `pw-link -l` shows which `REAPER:MIDI Input N` JACK port each hardware port is linked to. (3) Poll `GET /state/meters` *while* notes play, since a one-shot that has finished ringing reads −150. To make a test note without a player, link `Midi-Bridge:Midi Through: Port-0 (capture)` to the REAPER input port and `aseqsend -p 14:0 90 2B 64` (unlink afterwards). A keyboard hot-plugged while REAPER is running gets its own new `MIDI Input N` port. On an x86 Linux desktop (REAPER 7.85, PipeWire-JACK) it was linked automatically within seconds.
- 2026-12-15 — **Bar-aligned crop from a faint click track buried in a field recording.** (1) Find the click's band: split the per-bin spectral flux into ~40 log bands, autocorrelate each over a quiet stretch, and pick the band with the strongest peak (here 1.7–2.3 kHz at 0.41 s). (2) Grid-fit, don't pick: band-pass that range with an FFT filter, take a 1 ms log-envelope rise as the onset function, and brute-force period × phase to maximize its mean value on the grid; picking individual clicks gave 88 ms scatter. (3) Check drift by re-fitting a ±30 ms phase offset per section. (4) The click had no accent, so the downbeat came from the drums: the beats where sections start and end, plus the loudest hits, all landed on one beat-mod-4 phase. RS5K start/end = sample/total_frames (params 13/14); end = start + an exact number of beats in samples, so it loops cleanly.
- 2026-12-15 — **MIDI items made with `POST /state/items {"midi":true}` use 960 PPQ, not the guide's 480.** `end_ppq` 23040 came out as 24 beats. Give notes `start_time`/`end_time` in seconds, or read back `end_time` after writing. To drive an instrument track that already holds the user's audio item, use a separate trigger track with a MIDI-only send (Lua `CreateTrackSend`, then `I_SRCCHAN=-1`, `I_MIDIFLAGS=0`, `B_MAINSEND=0` on the source) instead of overlapping their item.
- 2026-12-15 — **An offline `POST /render` leaves REAPER's "Finished in 0:0N (Nx realtime)" window open. Close it before you finish.** On KDE Plasma Wayland, REAPER runs on Xwayland `DISPLAY=:1` with `XAUTHORITY=/run/user/1000/xauth_*` (`:0` refuses auth). List its windows with `xdotool search --pid $(pgrep -x reaper)` + `xwininfo` (look for IsViewable). REAPER ignores synthetic `xdotool key --window`. `windowactivate` can't take focus under KWin. js_ReaScriptAPI isn't installed, so `JS_Window_*` doesn't exist. What closes it is a WM_DELETE_WINDOW ClientMessage (ctypes + libX11, `XSendEvent`, type 33). Also: ReaClaw `POST /project/save` writes the file but leaves the title "[modified]" (`SetProjExtState` dirties it); finish with action 40026 (File: Save project) to clear it. Don't touch the user's own windows (FX windows, etc.).
- 2026-12-15: sfizz on a NEW track: TrackFX_AddByName writes its own `P ...sfizz:sfzfile` line (DefaultInstrument); replace that line in the chunk, don't insert a second one (the later line wins).
- 2026-12-15: Media Explorer selection is not readable via API (no js_ReaScriptAPI). Action 42088 (section 32063, sent with SWS BR_Win32_SendMessage WM_COMMAND to the "Media Explorer" hwnd found by walking GetMainHwnd children) makes ONE RS5K TRACK PER FILE, and option 42319 pops a modal "Assign MIDI Note" dialog that blocks ReaClaw. For a multi-sample instrument, just ask for the paths and write an SFZ.
- 2026-12-15: Silent instrument with MIDI arriving = check CC7/CC11 first: a controller fader (Oxygen slider 1 = CC7) can zero sfizz volume. Diagnose with a temp MIDI item containing CC7/CC11=127 + a note.
- 2026-12-15: LV2 file-path state (sfizz sfzfile, NAM #model) lives in a `<STATE ... >` sub-block inside the `<LV2` block, after `CFG`. Loose `P` lines outside STATE are dropped; TrackFX_SetNamedConfigParm(uri) returns false. NAM: `<STATE\nP http://github.com/mikeoliphant/neural-amp-modeler-lv2#model "path"\n>`. NAM is mono: set pins in/out mask 3 or the right channel bypasses it.
- 2026-12-15: sfizz remembers CCs in its STATE (`F ...sfizz#cc010` etc.): a noisy controller knob can leave it panned/quiet across restarts. Recenter with StuffMIDIMessage(0,0xB0,10,64) on the armed track.
- 2026-12-15 — **VIBE FM VST (CLAP) firmware swap without the GUI**: no param picks the
  firmware, but the CLAP `<STATE>` is `VIBEFM1\0` + u32 3 + len-prefixed firmware id
  + u32 blobsets + u32 paramsets + u32 0. Writing a minimal state with only the new
  id (e.g. `ghoulbox-fm1-dungeon-synth`, ids = basenames in
  `~/.local/share/VIBE FM/Firmware` → `~/studio/Library/firmwares/vibe-fm-unpacked`)
  loads that firmware. After load the state holds a ~1.1 MB wasm memory blob (the
  RPP grows ~2 MB) and is too large for ProjExtState: dump chunks to a file via io.open.
  Its exposed params (BPM, CLK=INT…) ignore TrackFX_SetParam, so tempo sync is still open.
- 2026-12-15 — **Cardinal on one x86 Linux rig loads no patches**: both `CLAP: Cardinal (DISTRHO)`
  and `Cardinal Synth` report an empty module list, even for the default patch, and stay
  empty after cardinal_patch.py inject. Unresolved; use ReaSynth/sfizz layers instead.
- 2026-12-15 — `GET/POST /state/chunk?target=track&index=N` uses a **1-based** N
  (track 0 in Lua = index 1). Check the NAME line before posting.
- 2026-12-16 — **Keybindings and custom actions are not reachable through the API.** Write `reaper-kb.ini` while REAPER is stopped. Format: `ACT 0 <section> "<hexid>" "Custom: name" <cmd> <cmd>…`, `KEY <mods 1=plain,5=shift> <VK> <cmd or _hexid> <section>`; Main (alt recording) = section 100. The "use alternate keyboard section when recording" pref is `kbd_usealt=1` (readable via `get_config_var_string`). Verify after launch with `kbd_enumerateActions` + `GetActionShortcutDesc`. **ReaClaw wipes them at startup whenever its DB has saved scripts.** The plugin-load reconcile calls `AddRemoveReaScript(...,commit=true)` per saved script before REAPER has loaded the keymap, so `reaper-kb.ini` is rewritten about 3 s after launch without its KEY/ACT lines. Seen with 95 saved scripts; with the plugin parked the file survived; a host with 0 saved scripts keeps its bindings. Check with `select count(*) from scripts` in `reaclawdb.sqlite`. Full workflow: `reaper-takes` skill.
- 2026-12-16 — **`POST /project/open {"discard_changes":true}` still raised "Save project X before closing?"** (1.18.2, dirty scratch project) and wedged the main thread. Queued calls pile up; `POST /queue/flush` before dismissing the dialog, or they fire afterwards. On KDE Wayland xdotool can't click or type into XWayland dialogs; an X11 `WM_DELETE_WINDOW` ClientMessage (ctypes, see `reaper-takes/wmdelete.py`) closes them (= Cancel).
- 2026-12-16 — **Read-only Lua probes: return data via `error("…")`** (shows up as `lua_error` in the response). `SetProjExtState` dirties the project, which then triggers save prompts on quit or project switch.
- 2026-11-29 — **Loading an .sfz into sfizz VST3 headlessly** (no GUI; the path
  isn't a param). Patch the track chunk via Lua Get/SetTrackStateChunk. The
  base64 body is: u32 component_size, u32 1, u64 state_version (5 on
  sfizz 1.2.3), then str8 sfz_path (u32 length *including* NUL, then bytes),
  then volume, voices, … Replace the empty str8 (`01 00 00 00 00`) with the
  path, add the size change to component_size AND to the u32 at byte 32 of
  the header's base64 line, and re-wrap at 96 bytes per line. Proof it loaded:
  sfizz writes the state back with the path normalised to forward slashes and
  a bigger size. A short render plus `/analysis/file` loudness confirms audio.
  Worked on Windows 1.18.2.
- 2026-11-29 — **Getting a small file onto a remote rig with no upload
  endpoint**: base64 it inside a `/execute/script` Lua body, decode it in Lua,
  `io.open(path,"wb")`, then read back the size. Fine for MIDI/sfz-size files,
  not for audio. `reaper.EnumerateFiles`/`EnumerateSubdirectories` with
  SetProjExtState as the return channel works as a remote `find`. Clear the
  extstate afterwards, because it gets saved into the .rpp.
- 2026-11-29 — `POST /project/new` is a silent no-op on Windows too (1.18.2):
  it returns ok but the old project stays open. What works: save, then Lua
  `if reaper.IsProjectDirty(0)==0 then reaper.Main_OnCommand(40860,0) end`
  (close current project tab). Because the project is saved there's no
  prompt, and REAPER drops to a blank untitled project. Setting
  SetProjExtState marks the project dirty, so clear and save first.
