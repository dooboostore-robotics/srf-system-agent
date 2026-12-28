import { say, t, tr } from 'srf-viz/i18n';
import { element } from 'srf-viz/util';

// 장비 자원(SystemAgent 노드): diagnostics 의 "Resources" 항목 — CPU · 코어별 · RAM · swap · GPU · 온도 · 이 프로세스 · 최근 2분 그래프
const HISTORY = 120;  // 1 Hz 기준 2분

const STYLE = `
.res-row[hidden], .res-cores[hidden] { display:none; }  /* display:flex 가 hidden 속성을 덮지 않게 */
.res-head { display:flex; justify-content:space-between; gap:8px; font-size:12px; margin-bottom:6px; }
.res-row { display:flex; align-items:center; gap:8px; margin:4px 0; font-size:12px; }
.res-row .label { width:52px; color:#8e9bb0; flex:none; }
.res-bar { flex:1; height:8px; background:rgba(255,255,255,.08); border-radius:4px; overflow:hidden; }
.res-bar > i { display:block; height:100%; width:0; background:var(--accent); }
.res-bar > i.warn { background:var(--warn); }
.res-bar > i.bad { background:var(--bad); }
.res-val { width:104px; text-align:right; color:#cdd6e4; font-variant-numeric:tabular-nums; flex:none; }
.res-cores { display:flex; gap:3px; align-items:flex-end; height:28px; margin:2px 0 8px 60px; }
.res-cores i { flex:1; background:var(--accent); min-height:2px; border-radius:2px 2px 0 0; }
.res-cores i.warn { background:var(--warn); }
.res-cores i.bad { background:var(--bad); }
.res-spark { width:100%; height:44px; background:rgba(255,255,255,.04); border-radius:4px; margin-top:6px; }
.res-note { font-size:11px; color:#8e9bb0; margin-top:4px; }
.res-cmds { display:flex; flex-wrap:wrap; gap:4px; margin-bottom:6px; }
.res-cmds button.danger { color:var(--bad); }
.res-term { height:320px; background:#000; border-radius:4px; overflow:hidden; }
.res-term[hidden] { display:none; }
`;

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

function installStyle() {
  if (document.getElementById('resources-plugin-style')) return;
  const style = document.createElement('style');
  style.id = 'resources-plugin-style';
  style.textContent = STYLE;
  document.head.append(style);
}

const levelClass = (percent: number) => (percent >= 90 ? 'bad' : percent >= 70 ? 'warn' : '');

function makeRow(parent: ParentNode, label: string) {
  const row = element('div', 'res-row');
  const bar = element('div', 'res-bar');
  const fill = document.createElement('i');
  bar.append(fill);
  const value = element('div', 'res-val', '-');
  row.append(element('div', 'label', label), bar, value);
  row.hidden = true;  // 값이 올 때만 보인다 (swap · GPU 는 없는 장비가 있다)
  parent.append(row);
  return {
    set(percent: number, text: string) {
      row.hidden = false;
      fill.style.width = `${Math.max(0, Math.min(100, percent))}%`;
      fill.className = levelClass(percent);
      say(value, text);
    },
    hide() { row.hidden = true; },
  };
}

type Preset = { title: SrfViz.Said; cmd: string; confirm?: SrfViz.Said; oneShot?: boolean };
type ResourcesHost = {
  onTopic(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  onTopic(name: 'system/terminal/out', callback: (message: SrfViz.Messages[2], origin: string) => void, options: SrfViz.TopicOptions): () => void;
  /** app = 꼬리표: 그 App 의 것을 부른다 */
  rpc(method: 'system/terminal/open', params: { cols: number; rows: number }): Promise<{ ok: true; id: number; app: string } | { ok: false; error?: string }>;
  rpc(method: 'system/terminal/resize' | 'system/terminal/close', params: { id: number; cols?: number; rows?: number }, timeoutMs: undefined, app: string): Promise<{ ok: boolean }>;
  rpc(method: 'system/command', params: { cmd: string; timeout_s: number }): Promise<{ ok: boolean; output?: string; error?: string }>;
  sendString(topic: string, text: string): void;
} & SrfViz.Host;

function resources(host: ResourcesHost) {
  installStyle();
  const body = host.addPanel(t('srf-system-agent.common.resources'));
  const head = element('div', 'res-head');
  const title = element('div', 'name', '-');
  const state = element('div', 'muted', t('srf-system-agent.resources.waiting'));
  head.append(title, state);
  const cpu = makeRow(body, 'CPU');
  const cores = element('div', 'res-cores');
  cores.hidden = true;
  body.append(cores);
  const mem = makeRow(body, 'RAM');
  const swap = makeRow(body, 'Swap');
  const gpu = makeRow(body, 'GPU');
  const vram = makeRow(body, 'VRAM');
  const spark = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  spark.setAttribute('class', 'res-spark');
  spark.setAttribute('viewBox', `0 0 ${HISTORY} 100`);
  spark.setAttribute('preserveAspectRatio', 'none');
  const lineCpu = document.createElementNS('http://www.w3.org/2000/svg', 'polyline');
  const lineMem = document.createElementNS('http://www.w3.org/2000/svg', 'polyline');
  for (const [line, color] of [[lineCpu, 'var(--accent)'], [lineMem, 'var(--warn)']] as const) {
    line.setAttribute('fill', 'none');
    line.setAttribute('stroke', color);
    line.setAttribute('stroke-width', '1.5');
    line.setAttribute('vector-effect', 'non-scaling-stroke');
    spark.append(line);
  }
  const detail = element('div', 'res-note', '');
  const legend = element('div', 'res-note', t('srf-system-agent.resources.cpu_green_ram_yellow_last'));
  body.prepend(head);
  body.append(spark, legend, detail);

  const history: Record<'cpu' | 'mem', number[]> = { cpu: [], mem: [] };
  let last = 0;

  const points = (values: number[]) => values.map((v, i) => `${HISTORY - values.length + i},${100 - Math.max(0, Math.min(100, v))}`).join(' ');
  const push = (list: number[], value: number) => { list.push(value); if (list.length > HISTORY) list.shift(); };

  host.onTopic('diagnostics', (message) => {
    for (const status of (message.status || [])) {
      if (status.name !== 'Resources') continue;
      last = performance.now();
      const v: Record<string, string> = Object.fromEntries((status.values || []).map((e) => [e.key, e.value]));
      const num = (key: string) => (v[key] !== undefined ? Number(v[key]) : NaN);
      say(title, status.hardware_id || t('srf-system-agent.common.resources'));
      state.textContent = status.message || '-';
      state.style.color = status.level >= 2 ? 'var(--bad)' : status.level === 1 ? 'var(--warn)' : 'var(--accent)';

      if (!Number.isNaN(num('cpu_percent'))) {
        cpu.set(num('cpu_percent'), `${num('cpu_percent').toFixed(0)} %`);
        push(history.cpu, num('cpu_percent'));
      }
      const coreList = (v.cpu_cores_percent || '').split(',').filter(Boolean).map(Number);
      cores.hidden = coreList.length === 0;
      cores.replaceChildren(...coreList.map((p) => {
        const bar = document.createElement('i');
        bar.style.height = `${Math.max(2, p)}%`;
        bar.className = levelClass(p);
        bar.title = `${p.toFixed(0)} %`;
        return bar;
      }));
      if (!Number.isNaN(num('mem_percent'))) {
        mem.set(num('mem_percent'), `${num('mem_used_mb')} / ${num('mem_total_mb')} MB`);
        push(history.mem, num('mem_percent'));
      }
      if (!Number.isNaN(num('swap_total_mb')) && num('swap_total_mb') > 0) {
        swap.set(100 * num('swap_used_mb') / num('swap_total_mb'), `${num('swap_used_mb')} / ${num('swap_total_mb')} MB`);
      } else {
        swap.hide();
      }
      if (!Number.isNaN(num('gpu_percent'))) {
        gpu.set(num('gpu_percent'), `${num('gpu_percent').toFixed(0)} % · ${v.gpu_temperature_c || '-'}°C`);
        vram.set(100 * num('gpu_mem_used_mb') / num('gpu_mem_total_mb'), `${num('gpu_mem_used_mb')} / ${num('gpu_mem_total_mb')} MB`);
      } else {
        gpu.hide();
        vram.hide();
      }
      lineCpu.setAttribute('points', points(history.cpu));
      lineMem.setAttribute('points', points(history.mem));
      const parts: SrfViz.Said[] = [];
      if (v.temperature_c) parts.push(t('srf-system-agent.resources.temperature_c_2', v.temperature_c));
      if (v.process_cpu_percent) parts.push(t('srf-system-agent.resources.this_process_cpu_one_core_2', v.process_cpu_percent));
      if (v.process_rss_mb) parts.push(`RSS ${v.process_rss_mb} MB`);
      if (v.load_avg) parts.push(`load ${v.load_avg}`);
      if (v.gpu_name) parts.push(v.gpu_name);
      say(detail, t((tr) => parts.map((part) => tr(part)).join(' · ')));
    }
  });

  initTerminal(host);

  setInterval(() => {  // 메시지가 끊기면 알린다
    if (last && performance.now() - last > 4000) {
      say(state, t('srf-system-agent.common.no_connection'));
      state.style.color = 'var(--bad)';
    }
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
  const body = host.addPanel(t('srf-system-agent.resources.commands_terminal'));
  const buttons = element('div', 'res-cmds');
  const box = element('div', 'res-term');
  box.hidden = true;
  const note = element('div', 'res-note', t('srf-system-agent.common.a_button_types_its_command'));
  body.append(buttons, box, note);
  let term: Terminal = null!;
  let fit: { fit(): void } = null!;
  let id: number | null = null;
  let app = '';  // 셸이 있는 App "이름#id" — 입력 · 크기 · 닫기는 여기로만, 출력도 여기 것만 (번호는 로봇마다 1 부터라 겹친다)
  let opening: Promise<boolean> | null = null;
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
      const reply = await host.rpc('system/terminal/open', { cols: term.cols, rows: term.rows }).catch((error): { ok: false; error: string } => ({ ok: false, error: error.message }));
      if (!reply.ok) {
        term.write(`[${tr('srf-system-agent.resources.cannot_open', reply.error)}]\r\n`);
        return false;
      }
      app = reply.app;
      id = reply.id;
      say(toggle, t('srf-system-agent.common.close_terminal'));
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
      say(toggle, t('srf-system-agent.common.open_terminal'));
    } else {
      term.write(value.data);
    }
  }, { allOrigins: true });  // 다른 로봇을 보는 동안에도

  const run = async (preset: Preset) => {
    if (preset.confirm && !window.confirm(`${tr(preset.title)}: ${tr(preset.confirm)}\n\n${preset.cmd}`)) return;
    if (!(await open())) return;
    if (preset.oneShot) {
      const reply = await host.rpc('system/command', { cmd: preset.cmd, timeout_s: 4 }).catch((error): { ok: boolean; output?: string; error?: string } => ({ ok: false, output: error.message }));
      term.write(`\r\n[${tr(preset.title)}] ${String(reply.output ?? reply.error ?? '').replace(/\n/g, '\r\n')}\r\n`);
      return;
    }
    type(`${preset.cmd}\r`);
  };

  const saved = (): { title: string; cmd: string }[] => { try { return JSON.parse(localStorage.getItem(SAVED_KEY)!) || []; } catch { return []; } };
  const toggle = element('button', '', t('srf-system-agent.common.open_terminal'));
  toggle.addEventListener('click', () => {
    if (id === null) { open(); return; }
    host.rpc('system/terminal/close', { id }, undefined, app).catch(() => ({ ok: false })).then((reply) => {  // {id, exit} 가 오면 정리된다
      if (!reply.ok) { id = null; say(toggle, t('srf-system-agent.common.open_terminal')); }  // 엔진이 다시 켜져 그 셸이 없다
    });
  });
  const render = () => {
    const add = element('button', '', t('srf-system-agent.common.button'));
    say(add, t((tr) => `${tr('srf-system-agent.resources.save_a_command_as_a')} ${tr(SAVE_WARNING)}`), 'title');
    add.addEventListener('click', () => {
      const cmd = window.prompt(`${tr('srf-system-agent.common.command_to_type_into_the')}\n${tr(SAVE_WARNING)}`);
      if (!cmd) return;
      const title = window.prompt(tr('srf-system-agent.common.button_name'), cmd.slice(0, 20));
      if (!title) return;
      localStorage.setItem(SAVED_KEY, JSON.stringify([...saved(), { title, cmd }]));
      render();
    });
    const made = saved().map((preset, index) => {
      const button = element('button', '', preset.title);
      button.title = preset.cmd;
      button.addEventListener('click', () => run(preset));
      button.addEventListener('contextmenu', (event) => {
        event.preventDefault();
        if (!window.confirm(tr('srf-system-agent.resources.delete_the_button', preset.title))) return;
        localStorage.setItem(SAVED_KEY, JSON.stringify(saved().filter((_, i) => i !== index)));
        render();
      });
      return button;
    });
    buttons.replaceChildren(toggle, ...PRESETS.map((preset) => {
      const button = element('button', preset.confirm ? 'danger' : '', preset.title);
      button.title = preset.cmd;
      button.addEventListener('click', () => run(preset));
      return button;
    }), ...made, add);
  };
  render();
}

export const plugins = { resources };
