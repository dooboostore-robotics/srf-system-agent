// <srf-system-agent-resources>: what the machine says about itself (SystemAgent, the "Resources" entry of diagnostics) and the last two minutes of CPU and RAM
import { elementDefine, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { elementOf } from 'srf-viz/util';

export type Status = SrfViz.Messages[10]['status'][number];

export interface Resources extends HTMLElement {
  show(status: Status): void;
  /** nothing came for a while: only the state says so, the last values stay */
  lost(): void;
}

const HISTORY = 120;  // 1 Hz 기준 2분
const levelClass = (percent: number) => (percent >= 90 ? 'bad' : percent >= 70 ? 'warn' : '');

export default (w: Window) => {
  const tagName = 'srf-system-agent-resources';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document);

  @elementDefine(tagName, { window: w })
  class ResourcesImpl extends w.HTMLElement implements Resources {
    private status: Status | null = null;
    private gone = false;
    private history = { cpu: [] as number[], mem: [] as number[] };

    @onConnectedBody
    render() {
      const row = (name: string, label: string) => `<div class="res-row" data-row="${name}" hidden><div class="label">${label}</div><div class="res-bar"><i></i></div><div class="res-val">-</div></div>`;
      const line = (name: string, color: string) => `<polyline data-line="${name}" fill="none" stroke="var(--${color})" stroke-width="1.5" vector-effect="non-scaling-stroke"></polyline>`;
      return `
        <style>
          srf-system-agent-resources { display:contents; }
          .res-row[hidden], .res-cores[hidden] { display:none; }  /* display:flex 가 hidden 속성을 덮지 않게 */
          .res-head { order:-1; display:flex; justify-content:space-between; gap:8px; font-size:12px; margin-bottom:6px; }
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
        </style>
        <div class="res-head"><div class="name">-</div><div class="muted">${t('srf-system-agent.resources.waiting')}</div></div>
        ${row('cpu', 'CPU')}
        <div class="res-cores" hidden></div>
        ${row('mem', 'RAM')}
        ${row('swap', 'Swap')}
        ${row('gpu', 'GPU')}
        ${row('vram', 'VRAM')}
        <svg class="res-spark" viewBox="0 0 ${HISTORY} 100" preserveAspectRatio="none">${line('cpu', 'accent')}${line('mem', 'warn')}</svg>
        <div class="res-note">${t('srf-system-agent.resources.cpu_green_ram_yellow_last')}</div>
        <div class="res-note" data-detail></div>
      `;
    }

    show(status: Status) {
      if (status.hardware_id !== this.status?.hardware_id) this.history = { cpu: [], mem: [] };  // another machine: its own graph
      this.status = status;
      this.gone = false;
      const values = new Map((status.values || []).map((entry) => [entry.key, Number(entry.value)]));
      for (const [list, value] of [[this.history.cpu, values.get('cpu_percent')], [this.history.mem, values.get('mem_percent')]] as const) {
        if (value === undefined || Number.isNaN(value)) continue;
        list.push(value);
        if (list.length > HISTORY) list.shift();
      }
      if (this.firstElementChild) this.draw();
    }

    lost() {
      this.gone = true;
      if (this.firstElementChild) this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    draw() {
      const { status, history } = this;
      if (!status) return;
      const find = <E extends Element = HTMLElement>(selector: string) => this.querySelector<E>(selector)!;
      const v: Record<string, string> = Object.fromEntries((status.values || []).map((entry) => [entry.key, entry.value]));
      const num = (key: string) => (v[key] !== undefined ? Number(v[key]) : NaN);
      const bar = (name: string, on: boolean, percent: number, text: string) => {
        const row = find(`[data-row=${name}]`), fill = row.querySelector('i')!;
        row.hidden = !on;  // 값이 올 때만 보인다 (swap · GPU 는 없는 장비가 있다)
        if (!on) return;
        fill.style.width = `${Math.max(0, Math.min(100, percent))}%`;
        fill.className = levelClass(percent);
        say(row.querySelector<HTMLElement>('.res-val')!, text);
      };
      say(find('.res-head > .name'), status.hardware_id || t('srf-system-agent.common.resources'));
      const state = find('.res-head > .muted');
      say(state, this.gone ? t('srf-system-agent.common.no_connection') : status.message || '-');
      state.style.color = this.gone || status.level >= 2 ? 'var(--bad)' : status.level === 1 ? 'var(--warn)' : 'var(--accent)';

      const cpu = num('cpu_percent'), mem = num('mem_percent'), swap = num('swap_total_mb'), gpu = num('gpu_percent');
      if (!Number.isNaN(cpu)) bar('cpu', true, cpu, `${cpu.toFixed(0)} %`);
      if (!Number.isNaN(mem)) bar('mem', true, mem, `${num('mem_used_mb')} / ${num('mem_total_mb')} MB`);
      bar('swap', swap > 0, 100 * num('swap_used_mb') / swap, `${num('swap_used_mb')} / ${swap} MB`);
      bar('gpu', !Number.isNaN(gpu), gpu, `${gpu.toFixed(0)} % · ${v.gpu_temperature_c || '-'}°C`);
      bar('vram', !Number.isNaN(gpu), 100 * num('gpu_mem_used_mb') / num('gpu_mem_total_mb'), `${num('gpu_mem_used_mb')} / ${num('gpu_mem_total_mb')} MB`);
      const cores = find('.res-cores'), list = (v.cpu_cores_percent || '').split(',').filter(Boolean).map(Number);
      cores.hidden = list.length === 0;
      cores.replaceChildren(...list.map((percent) => {
        const core = element('i', levelClass(percent));
        core.style.height = `${Math.max(2, percent)}%`;
        core.title = `${percent.toFixed(0)} %`;
        return core;
      }));
      for (const name of ['cpu', 'mem'] as const) {
        const values = history[name];
        find<SVGPolylineElement>(`[data-line=${name}]`).setAttribute('points', values.map((value, i) => `${HISTORY - values.length + i},${100 - Math.max(0, Math.min(100, value))}`).join(' '));
      }
      const parts: SrfViz.Said[] = [];
      if (v.temperature_c) parts.push(t('srf-system-agent.resources.temperature_c_2', v.temperature_c));
      if (v.process_cpu_percent) parts.push(t('srf-system-agent.resources.this_process_cpu_one_core_2', v.process_cpu_percent));
      if (v.process_rss_mb) parts.push(`RSS ${v.process_rss_mb} MB`);
      if (v.load_avg) parts.push(`load ${v.load_avg}`);
      if (v.gpu_name) parts.push(v.gpu_name);
      say(find('[data-detail]'), t((tr) => parts.map((part) => tr(part)).join(' · ')));
    }
  }

  return tagName;
};
