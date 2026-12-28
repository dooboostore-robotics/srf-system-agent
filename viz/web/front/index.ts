import { t, tr } from 'srf-viz/i18n';
import defineCommandsTerminal, { type CommandsTerminal, type Preset } from './CommandsTerminal.ts';
import defineResources, { type Resources } from './Resources.ts';

// 장비 자원(SystemAgent 노드): diagnostics 의 "Resources" 항목 — CPU · 코어별 · RAM · swap · GPU · 온도 · 이 프로세스 · 최근 2분 그래프

// 장비 명령 버튼: 웹 터미널에 쳐 준다. confirm 이 있으면 확인 창 뒤. oneShot 은 터미널이 아니라 system/command 로 (엔진의 자식 sh 라 $PPID = 엔진).
// 엔진 다시 켜기: viz/core/terminal_text.hpp 의 RESTART_ENGINE 과 같은 글 (까닭은 거기). 명령줄은 화면에 찍지 않는다 — 토큰이 들 수 있다
const RESTART_ENGINE = "setsid -f bash -c '{ while IFS= read -r -d \"\" e; do export \"$e\"; done; true; } </proc/$1/environ || exit 1; "
  + "p=$1; c=$(mktemp) && cat /proc/$p/cmdline >$c || exit 1; d=$(readlink /proc/$p/cwd); "
  + "l=$(readlink /proc/$p/fd/1); case \"$l\" in /*) ;; *) l=/dev/null ;; esac; sleep 1; kill $p; "
  + "for i in $(seq 50); do readlink /proc/$p/exe >/dev/null || break; sleep 0.2; done; kill -9 $p 2>/dev/null; "
  + "cd \"$d\" && exec <$c && rm -f $c && exec xargs -0 env >\"$l\" 2>&1' bash $PPID </dev/null >/dev/null 2>&1; "
  + "echo \"Engine pid $PPID: stops in 1 s and starts again with the same command\"";
const PRESETS: Preset[] = [
  { title: t('srf-system-agent.common.network'), cmd: 'ip -br addr' },
  { title: 'WiFi', cmd: 'nmcli -f IN-USE,SSID,SIGNAL,RATE dev wifi 2>/dev/null || iwconfig' },
  { title: t('srf-system-agent.common.disk'), cmd: 'df -h' },
  { title: 'uptime', cmd: 'uptime' },
  { title: t('srf-system-agent.common.restart_the_engine'), cmd: RESTART_ENGINE, oneShot: true, confirm: t('srf-system-agent.common.stops_the_engine_and_starts') },
  { title: t('srf-system-agent.common.reboot'), cmd: 'sudo reboot', confirm: t('srf-system-agent.common.reboots_the_robot_the_terminal') },
  { title: t('srf-system-agent.common.power_off'), cmd: 'sudo shutdown -h now', confirm: t('srf-system-agent.common.turns_the_robot_off_it') },
];
const SAVE_WARNING = t('srf-system-agent.common.do_not_put_in_passwords');
const SAVED_KEY = 'srf.resources.commands';  // 직접 만든 버튼 [{title, cmd}]

type ResourcesHost = {
  onTopic(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  onTopic(name: 'system/terminal/out', callback: (message: SrfViz.Messages[2], origin: string) => void, options: SrfViz.TopicOptions): () => void;
  /** app = 꼬리표: 그 App 의 것을 부른다 */
  rpc(method: 'system/terminal/open', params: { cols: number; rows: number }, timeoutMs: undefined, app: string): Promise<{ ok: true; id: number; app: string } | { ok: false; error?: string }>;
  rpc(method: 'system/terminal/resize' | 'system/terminal/close', params: { id: number; cols?: number; rows?: number }, timeoutMs: undefined, app: string): Promise<{ ok: boolean }>;
  rpc(method: 'system/command', params: { cmd: string; timeout_s: number }, timeoutMs: undefined, app: string): Promise<{ ok: boolean; output?: string; error?: string }>;
  sendString(topic: string, text: string): void;
} & SrfViz.Host;

function resources(host: ResourcesHost) {
  const panel = document.createElement(defineResources(window)) as Resources;
  host.addPanel(t('srf-system-agent.common.resources')).append(panel);
  let last = 0;
  host.onTopic('diagnostics', (message) => {
    for (const status of (message.status || [])) {
      if (status.name !== 'Resources') continue;
      last = performance.now();
      panel.show(status);
    }
  });

  initTerminal(host);

  setInterval(() => {  // 메시지가 끊기면 알린다
    if (last && performance.now() - last > 4000) panel.lost();
  }, 1000);
}

/** xterm.js: 뷰어가 /vendor/xterm 으로 준다. 여기서 쓰는 몫만 */
interface Terminal {
  cols: number;
  rows: number;
  open(parent: HTMLElement): void;
  loadAddon(addon: unknown): void;
  onData(callback: (data: string) => void): void;
  onResize(callback: (size: { cols: number; rows: number }) => void): void;
  write(data: string): void;
  focus(): void;
}

// 웹 터미널 (system_agent 의 system/terminal/* · 토픽 system/terminal/out). [열기] 를 눌러야 로봇에 셸이 열린다
function initTerminal(host: ResourcesHost) {
  const saved = (): { title: string; cmd: string }[] => { try { return JSON.parse(localStorage.getItem(SAVED_KEY)!) || []; } catch { return []; } };
  const panel = document.createElement(defineCommandsTerminal(window)) as CommandsTerminal, { box } = panel;
  panel.presets = PRESETS;
  panel.saved = saved();
  panel.warning = SAVE_WARNING;
  let term: Terminal = null!;
  let fit: { fit(): void } = null!;
  let id: number | null = null;
  let app = '';  // 셸이 있는 App "이름#id" — 입력 · 크기 · 닫기는 여기로만, 출력도 여기 것만 (번호는 로봇마다 1 부터라 겹친다)
  let opening: Promise<boolean> | null = null;
  // 명령이 갈 곳은 하나: 셸이 열려 있으면 (여는 중이면) 그 App, 아니면 기준 ★
  const target = () => (id !== null || opening ? app : host.reference());
  const tell = () => panel.opened(id !== null, app === host.reference() ? '' : host.appLabel(app));
  window.addEventListener('app-reference', tell);
  let queue = '';
  let flushTimer = 0;

  // 입력은 토픽으로 (응답을 기다리지 않는다): 서비스는 키마다 왕복 · 로봇의 RPC 줄 (다른 느린 서비스 뒤) 에 서서 느리고 5 s 에 끊겼다.
  // 같은 틱에 온 키는 모아 한 번에, 긴 붙여넣기는 4096 자씩 (선 위 문자열 65535 바이트 한계)
  const flush = () => {
    flushTimer = 0;
    if (id === null) { queue = ''; return; }
    for (let at = 0; at < queue.length; at += 4096) {
      host.sendString(`system/terminal/in\0${app}`, JSON.stringify({ id, data: queue.slice(at, at + 4096) }));
    }
    queue = '';
  };
  const type = (data: string) => { queue += data; if (!flushTimer) flushTimer = setTimeout(flush, 0); };

  const open = async () => {
    if (id !== null) return true;
    if (opening) return opening;
    app = host.reference();  // 여는 동안 ★ 이 바뀌어도 여기에 연다
    opening = (async () => {
      if (!term) {
        if (!document.getElementById('xterm-style')) {
          const link = document.createElement('link');
          link.id = 'xterm-style';
          link.rel = 'stylesheet';
          link.href = '/vendor/xterm/xterm.css';
          document.head.append(link);
        }
        // @ts-expect-error 뷰어가 주는 파일이라 타입이 없다
        const [{ Terminal }, { FitAddon }] = await Promise.all([import('/vendor/xterm/xterm.mjs'), import('/vendor/xterm/addon-fit.mjs')]);
        term = new Terminal({ fontSize: 12, scrollback: 5000, convertEol: false });
        fit = new FitAddon();
        term.loadAddon(fit);
        box.hidden = false;
        term.open(box);
        term.onData(type);
        term.onResize(({ cols, rows }) => { if (id !== null) host.rpc('system/terminal/resize', { id, cols, rows }, undefined, app).catch(() => {}); });
        new ResizeObserver(() => { if (!box.hidden) fit.fit(); }).observe(box);
      }
      box.hidden = false;
      fit.fit();
      const reply = await host.rpc('system/terminal/open', { cols: term.cols, rows: term.rows }, undefined, app).catch((error): { ok: false; error: string } => ({ ok: false, error: error.message }));
      if (!reply.ok) {
        term.write(`[${tr('srf-system-agent.resources.cannot_open', reply.error)}]\r\n`);
        return false;
      }
      app = reply.app;
      id = reply.id;
      tell();
      term.focus();
      return true;
    })();
    try { return await opening; } finally { opening = null; }
  };

  host.onTopic('system/terminal/out', (message, origin) => {
    let value;
    try { value = JSON.parse(message.data); } catch { return; }
    if (id === null || value.id !== id || (origin && origin !== app)) return;
    if (value.exit !== undefined) {
      term.write(`\r\n[${tr('srf-system-agent.resources.shell_ended_exit', value.exit, value.reason ? ` · ${value.reason === 'idle' ? tr('srf-system-agent.common.no_input') : value.reason}` : '')}]\r\n`);
      id = null;
      tell();
    } else {
      term.write(value.data);
    }
  }, { allOrigins: true });  // 다른 로봇을 보는 동안에도

  const run = async (preset: Preset) => {
    const to = host.appLabel(target());
    if (preset.confirm && !window.confirm(`${to && `${tr('srf-system-agent.resources.runs_on', to)}\n`}${tr(preset.title)}: ${tr(preset.confirm)}\n\n${preset.cmd}`)) return;
    if (!(await open())) return;
    term.focus();  // 셸이 이미 열려 있었으면 초점이 단추에 남아 Enter 가 또 누른다
    if (preset.oneShot) {
      const reply = await host.rpc('system/command', { cmd: preset.cmd, timeout_s: 4 }, undefined, app).catch((error): { ok: boolean; output?: string; error?: string } => ({ ok: false, output: error.message }));
      term.write(`\r\n[${tr(preset.title)}] ${String(reply.output ?? reply.error ?? '').replace(/\n/g, '\r\n')}\r\n`);
      return;
    }
    type(`${preset.cmd}\r`);
  };

  const keep = (list: { title: string; cmd: string }[]) => { localStorage.setItem(SAVED_KEY, JSON.stringify(list)); panel.keep(list); };
  panel.run = run;
  panel.toggle = () => {
    if (id === null) { open(); return; }
    host.rpc('system/terminal/close', { id }, undefined, app).catch(() => ({ ok: false })).then((reply) => {  // {id, exit} 가 오면 정리된다
      if (!reply.ok) { id = null; tell(); }  // 엔진이 다시 켜져 그 셸이 없다
    });
  };
  panel.add = () => {
    const cmd = window.prompt(`${tr('srf-system-agent.common.command_to_type_into_the')}\n${tr(SAVE_WARNING)}`);
    if (!cmd) return;
    const title = window.prompt(tr('srf-system-agent.common.button_name'), cmd.slice(0, 20));
    if (title) keep([...saved(), { title, cmd }]);
  };
  panel.forget = (index) => {
    if (window.confirm(tr('srf-system-agent.resources.delete_the_button', panel.saved[index].title))) keep(saved().filter((_, i) => i !== index));
  };
  host.addPanel(t('srf-system-agent.resources.commands_terminal')).append(panel);
}

export const plugins = { resources };
