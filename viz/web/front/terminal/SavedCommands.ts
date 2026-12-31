import type { Preset } from './CommandsTerminal.ts';

const KEY = 'srf.resources.commands';

/** 직접 만든 버튼 [{title, cmd}]: 이 브라우저에 남는다 */
export class SavedCommands {
  constructor(private readonly window: Window) {}

  get all(): Preset[] { try { return JSON.parse(this.window.localStorage.getItem(KEY)!) || []; } catch { return []; } }  // a browser that keeps nothing throws at localStorage itself
  add(one: Preset) { this.keep([...this.all, one]); }
  remove(index: number) { this.keep(this.all.filter((_, i) => i !== index)); }

  private keep(list: Preset[]) { this.window.localStorage.setItem(KEY, JSON.stringify(list)); }
}
