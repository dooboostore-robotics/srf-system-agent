import { tr } from 'srf-viz/i18n';

/** app = 꼬리표: 그 App 의 것을 부른다 */
export type ShellHost = {
  subscribe(name: 'system/terminal/out', callback: (message: SrfViz.Messages[2], origin: string) => void, options: SrfViz.TopicOptions): () => void;
  callService(name: 'system/terminal/open', request: { cols: number; rows: number }, options: { app: string }): Promise<{ ok: true; id: number; app: string } | { ok: false; error?: string }>;
  callService(name: 'system/terminal/resize' | 'system/terminal/close', request: { id: number; cols?: number; rows?: number }, options: { app: string }): Promise<{ ok: boolean }>;
  callService(name: 'system/command', request: { cmd: string; timeout_s: number }, options: { app: string }): Promise<{ ok: boolean; output?: string; error?: string }>;
  publishString(topic: string, text: string): void;
} & SrfViz.Host;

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

const MOST = 4096;  // 자, 한 번에 보내는 입력 (선 위 문자열 65535 바이트 한계)

/** 로봇의 셸 하나와 그것을 보이는 터미널 (system_agent 의 system/terminal/* · 토픽 system/terminal/out). 열어야 로봇에 셸이 열린다 */
export class Shell {
  private term: Terminal = null!;  // 처음 열 때 만든다
  private fit: { fit(): void } = null!;
  private id: number | null = null;
  private opening: Promise<boolean> | null = null;
  private queue = '';
  private flushTimer = 0;
  /** 셸이 있는 App "이름#id" — 입력 · 크기 · 닫기는 여기로만, 출력도 여기 것만 (번호는 로봇마다 1 부터라 겹친다) */
  app = '';

  /** changed: 열렸거나 닫혔거나 기준 ★ 이 바뀌었다 */
  constructor(private readonly host: ShellHost, private readonly box: HTMLElement, private readonly changed: () => void) {
    host.references.subscribe(changed);
    host.subscribe('system/terminal/out', ({ data }, origin) => this.receive(data, origin), { allOrigins: true });  // 다른 로봇을 보는 동안에도
  }

  get on() { return this.id !== null; }
  /** 명령이 갈 곳은 하나: 셸이 열려 있으면 (여는 중이면) 그 App, 아니면 기준 ★ */
  get target() { return this.on || this.opening ? this.app : this.host.reference(); }
  /** 셸이 기준 ★ 이 아닌 App 에 있으면 그 이름 */
  get elsewhere() { return this.app === this.host.reference() ? '' : this.host.appLabel(this.app); }

  write(text: string) { this.term.write(text); }
  focus() { this.term.focus(); }

  // 입력은 토픽으로 (응답을 기다리지 않는다): 서비스는 키마다 왕복 · 로봇의 RPC 줄 (다른 느린 서비스 뒤) 에 서서 느리고 5 s 에 끊겼다.
  // 같은 틱에 온 키는 모아 한 번에, 긴 붙여넣기는 나눠서
  type(data: string) {
    this.queue += data;
    if (!this.flushTimer) this.flushTimer = this.host.window.setTimeout(() => this.flush(), 0);
  }
  private flush() {
    const { id, app, queue } = this;
    this.flushTimer = 0;
    this.queue = '';
    if (id === null) return;
    for (let at = 0; at < queue.length; at += MOST) this.host.publishString(`system/terminal/in\0${app}`, JSON.stringify({ id, data: queue.slice(at, at + MOST) }));
  }

  async open() {
    if (this.on) return true;
    if (this.opening) return this.opening;
    this.app = this.host.reference();  // 여는 동안 ★ 이 바뀌어도 여기에 연다
    this.opening = this.start();
    try { return await this.opening; } finally { this.opening = null; }
  }

  toggle() {
    const { id } = this;
    if (id === null) { this.open(); return; }
    this.host.callService('system/terminal/close', { id }, { app: this.app }).catch(() => ({ ok: false })).then((reply) => {  // {id, exit} 가 오면 정리된다
      if (!reply.ok) this.end();  // 엔진이 다시 켜져 그 셸이 없다
    });
  }

  private async start() {
    if (!this.term) await this.load();
    this.box.hidden = false;
    this.fit.fit();
    const { cols, rows } = this.term;
    const reply = await this.host.callService('system/terminal/open', { cols, rows }, { app: this.app }).catch((error): { ok: false; error: string } => ({ ok: false, error: error.message }));
    if (!reply.ok) {
      this.write(`[${tr('srf-system-agent.resources.cannot_open', reply.error)}]\r\n`);
      return false;
    }
    this.app = reply.app;
    this.id = reply.id;
    this.changed();
    this.focus();
    return true;
  }

  private async load() {
    const { box, host } = this, { window } = host, { document } = window;
    if (!document.getElementById('xterm-style')) document.head.append(Object.assign(document.createElement('link'), { id: 'xterm-style', rel: 'stylesheet', href: '/vendor/xterm/xterm.css' }));
    // @ts-expect-error 뷰어가 주는 파일이라 타입이 없다
    const [{ Terminal }, { FitAddon }] = await Promise.all([import('/vendor/xterm/xterm.mjs'), import('/vendor/xterm/addon-fit.mjs')]);
    const term: Terminal = this.term = new Terminal({ fontSize: 12, scrollback: 5000, convertEol: false });
    this.fit = new FitAddon();
    term.loadAddon(this.fit);
    box.hidden = false;
    term.open(box);
    term.onData((data) => this.type(data));
    term.onResize(({ cols, rows }) => { if (this.id !== null) host.callService('system/terminal/resize', { id: this.id, cols, rows }, { app: this.app }).catch(() => {}); });
    new window.ResizeObserver(() => { if (!box.hidden) this.fit.fit(); }).observe(box);
  }

  private receive(text: string, origin: string) {
    let value;
    try { value = JSON.parse(text); } catch { return; }
    if (this.id === null || value.id !== this.id || (origin && origin !== this.app)) return;
    if (value.exit === undefined) { this.write(value.data); return; }
    this.write(`\r\n[${tr('srf-system-agent.resources.shell_ended_exit', value.exit, value.reason ? ` · ${value.reason === 'idle' ? tr('srf-system-agent.common.no_input') : value.reason}` : '')}]\r\n`);
    this.end();
  }

  private end() {
    this.id = null;
    this.changed();
  }
}
