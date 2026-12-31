import { DeviceStatus } from 'srf-viz/device_status';
import { t } from 'srf-viz/i18n';
import defineResources, { type Resources } from './Resources.ts';
import defineCommandsTerminal, { type CommandsTerminal } from './terminal/CommandsTerminal.ts';
import { Commands } from './terminal/Commands.ts';
import { Shell, type ShellHost } from './terminal/Shell.ts';

export type ResourcesHost = ShellHost & {
  subscribe(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
} & SrfViz.Host;

/**
 * 장비 (SystemAgent 노드), 탭 하나에 패널 둘: 자원 — diagnostics 의 "Resources" 항목 (CPU · 코어별 · RAM · swap · GPU · 온도 · 이 프로세스 · 최근 2분 그래프), 명령 · 터미널
 */
export class ResourcesPlugin implements SrfViz.PluginDefinition {
  private readonly status: DeviceStatus;
  private timer = 0;
  readonly menu: [SrfViz.PluginMenu<Resources>, SrfViz.PluginMenu<CommandsTerminal>];

  constructor(host: ResourcesHost) {
    const { window } = host, { document } = window;
    const resources = document.createElement(defineResources(window)) as Resources, terminal = document.createElement(defineCommandsTerminal(window)) as CommandsTerminal;
    this.status = new DeviceStatus(host, 'Resources', (status) => resources.show(status));  // 안 보여도 받는다: 최근 2분 그래프
    this.menu = [
      {
        title: t('srf-system-agent.common.resources'),
        factory: resources,
        connected: () => {
          const check = () => { if (!this.status.now) resources.lost(); };  // 메시지가 끊기면 알린다
          this.timer = window.setInterval(check, 1000);
          check();
        },
        disconnected: () => window.clearInterval(this.timer),
      },
      { title: t('srf-system-agent.resources.commands_terminal'), factory: terminal },
    ];
    const shell = new Shell(host, terminal.box, () => terminal.opened(shell.on, shell.elsewhere)), commands = new Commands(host, shell, (saved) => terminal.keep(saved));
    Object.assign(terminal, {
      presets: commands.presets, saved: commands.saved, warning: commands.warning,
      toggle: () => shell.toggle(), run: (preset) => commands.run(preset), add: () => commands.add(), forget: (index) => commands.forget(index, terminal.saved[index].title),
    } satisfies Partial<CommandsTerminal>);
  }
}
