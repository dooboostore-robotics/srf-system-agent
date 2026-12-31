// <srf-system-agent-terminal>: the buttons of the commands and the box of the terminal. It only says which button was pressed: what is asked first and what is sent is in Commands.ts and Shell.ts
import { elementDefine, eventClickDelegateLight, eventContextmenuDelegateLight, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { elementOf } from 'srf-viz/util';

export type Preset = { title: SrfViz.Said; cmd: string; confirm?: SrfViz.Said; oneShot?: boolean };

export interface CommandsTerminal extends HTMLElement {
  /** All of these are set before the element is on the page. warning: what must not be kept in a button */
  presets: readonly Preset[];
  saved: readonly Preset[];
  warning: SrfViz.Said;
  /** the button that opens and closes the terminal */
  toggle(): void;
  run(preset: Preset): void;
  /** a button of one's own: made anew · asked to be deleted */
  add(): void;
  forget(index: number): void;
  /** the terminal of xterm lives in it */
  readonly box: HTMLElement;
  /** is a shell open? elsewhere: the App it is on, when that is not the reference ('' = it is) */
  opened(on: boolean, elsewhere: string): void;
  keep(saved: readonly Preset[]): void;
}

export default (w: Window) => {
  const tagName = 'srf-system-agent-terminal';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document);

  @elementDefine(tagName, { window: w })
  class CommandsTerminalImpl extends w.HTMLElement implements CommandsTerminal {
    presets: readonly Preset[] = [];
    saved: readonly Preset[] = [];
    warning: SrfViz.Said = '';
    toggle!: CommandsTerminal['toggle'];
    run!: CommandsTerminal['run'];
    add!: CommandsTerminal['add'];
    forget!: CommandsTerminal['forget'];
    readonly box = element('div', 'res-term');
    private on = false;
    private elsewhere = '';
    @query('.res-cmds') private buttons!: HTMLElement | null;

    constructor() {
      super();
      this.box.hidden = true;
    }

    @onConnectedBody
    render() {
      return `
        <style>
          srf-system-agent-terminal { display:contents; }
          .res-cmds { display:flex; flex-wrap:wrap; gap:4px; margin-bottom:6px; }
          .res-cmds button.danger { color:var(--bad); }
          .res-term { height:320px; background:#000; border-radius:4px; overflow:hidden; }
          .res-term[hidden] { display:none; }
          .res-note { font-size:11px; color:#8e9bb0; margin-top:4px; }
        </style>
        <div class="res-cmds"></div>
        <div class="res-note">${t('srf-system-agent.common.a_button_types_its_command')}</div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.buttons!.after(this.box);
      this.draw();
    }

    opened(on: boolean, elsewhere: string) {  // only the text: the button may be held down now
      this.on = on;
      this.elsewhere = elsewhere;
      const button = this.querySelector<HTMLElement>('[data-toggle]');
      if (button) say(button, this.name());
    }

    private name() {
      if (!this.on) return t('srf-system-agent.common.open_terminal');
      return this.elsewhere ? t('srf-system-agent.resources.close_terminal_on', this.elsewhere) : t('srf-system-agent.common.close_terminal');
    }

    keep(saved: readonly Preset[]) {
      this.saved = saved;
      if (this.buttons) this.draw();
    }

    // Names and commands can come from outside: they go in as text, never as HTML
    private draw() {
      const button = (name: 'toggle' | 'preset' | 'saved' | 'add', label: SrfViz.Said, title: SrfViz.Said = '', index = 0, className = '') => {
        const node = element('button', className, label);
        node.dataset[name] = String(index);
        if (title) say(node, title, 'title');
        return node;
      };
      this.buttons!.replaceChildren(
        button('toggle', this.name()),
        ...this.presets.map(({ title, cmd, confirm }, i) => button('preset', title, cmd, i, confirm ? 'danger' : '')),
        ...this.saved.map(({ title, cmd }, i) => button('saved', title, cmd, i)),
        button('add', t('srf-system-agent.common.button'), t((tr) => `${tr('srf-system-agent.resources.save_a_command_as_a')} ${tr(this.warning)}`)),
      );
    }

    private index(event: Event, name: 'preset' | 'saved') { return Number((event.target as HTMLElement).closest('button')!.dataset[name]); }

    @eventClickDelegateLight('[data-toggle]')
    onToggle() { this.toggle(); }

    @eventClickDelegateLight('[data-preset]')
    onPreset(event: Event) { this.run(this.presets[this.index(event, 'preset')]); }

    @eventClickDelegateLight('[data-saved]')
    onSaved(event: Event) { this.run(this.saved[this.index(event, 'saved')]); }

    @eventContextmenuDelegateLight('[data-saved]')
    onRemove(event: Event) {
      event.preventDefault();
      this.forget(this.index(event, 'saved'));
    }

    @eventClickDelegateLight('[data-add]')
    onAdd() { this.add(); }
  }

  return tagName;
};
