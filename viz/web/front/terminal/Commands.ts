import { tr } from 'srf-viz/i18n';
import type { Preset } from './CommandsTerminal.ts';
import { PRESETS, SAVE_WARNING } from './presets.ts';
import { SavedCommands } from './SavedCommands.ts';
import type { Shell, ShellHost } from './Shell.ts';

/** 장비 명령 버튼: 웹 터미널에 쳐 준다. confirm 이 있으면 확인 창 뒤. oneShot 은 터미널이 아니라 system/command 로 */
export class Commands {
  readonly presets = PRESETS;
  readonly warning = SAVE_WARNING;
  private readonly mine: SavedCommands;

  /** kept: 직접 만든 버튼이 바뀌었다 */
  constructor(private readonly host: ShellHost, private readonly shell: Shell, private readonly kept: (saved: Preset[]) => void) { this.mine = new SavedCommands(host.window); }

  get saved() { return this.mine.all; }

  async run(preset: Preset) {
    const { host, shell } = this, to = host.appLabel(shell.target);
    if (preset.confirm && !host.window.confirm(`${to && `${tr('srf-system-agent.resources.runs_on', to)}\n`}${tr(preset.title)}: ${tr(preset.confirm)}\n\n${preset.cmd}`)) return;
    if (!(await shell.open())) return;
    shell.focus();  // 셸이 이미 열려 있었으면 초점이 단추에 남아 Enter 가 또 누른다
    if (preset.oneShot) {
      const reply = await host.callService('system/command', { cmd: preset.cmd, timeout_s: 4 }, { app: shell.app }).catch((error): { ok: boolean; output?: string; error?: string } => ({ ok: false, output: error.message }));
      shell.write(`\r\n[${tr(preset.title)}] ${String(reply.output ?? reply.error ?? '').replace(/\n/g, '\r\n')}\r\n`);
      return;
    }
    shell.type(`${preset.cmd}\r`);
  }

  add() {
    const { window } = this.host, cmd = window.prompt(`${tr('srf-system-agent.common.command_to_type_into_the')}\n${tr(this.warning)}`);
    if (!cmd) return;
    const title = window.prompt(tr('srf-system-agent.common.button_name'), cmd.slice(0, 20));
    if (!title) return;
    this.mine.add({ title, cmd });
    this.kept(this.saved);
  }

  /** title: 화면에 보이는 그 버튼의 이름 */
  forget(index: number, title: SrfViz.Said) {
    if (!this.host.window.confirm(tr('srf-system-agent.resources.delete_the_button', title))) return;
    this.mine.remove(index);
    this.kept(this.saved);
  }
}
