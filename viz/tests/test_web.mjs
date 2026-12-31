// The commands of the web panel in a real Chrome, with two played Apps: node test_web.mjs <srf_system_agent_viz_web_viewer> <srf-viz>
// Everything goes to one App, also while the reference is another one, and the question says which. Nothing leaves the page: system/* is answered here
import assert from 'node:assert/strict';
import { pathToFileURL } from 'node:url';

const { hasChrome, open, sleep } = await import(pathToFileURL(process.argv[3] + '/tests/web/browser.mjs'));
const { gateway } = await import(pathToFileURL(process.argv[3] + '/tests/web/gateway.mjs'));
if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const A = 'robot_a#aaaaaaaaaaaaaaaa', B = 'robot_b#bbbbbbbbbbbbbbbb';
const TEXTS = {
  en: { open: 'Open terminal', close: 'Close terminal', closeA: 'Close terminal (robot_a#aaaaaa)', restart: 'Restart the engine', reboot: 'Reboot', off: 'Power off', on: 'Runs on: ' },
  ko: { open: '터미널 열기', close: '터미널 닫기', closeA: '터미널 닫기 (robot_a#aaaaaa)', restart: '엔진 다시 켜기', reboot: '재부팅', off: '전원 끄기', on: '실행할 App: ' },
};
const server = await gateway(process.argv[2]);
try {
  for (const [lang, text] of Object.entries(TEXTS)) {
    const page = await open(`${server.url}?debug&lang=${lang}`, { before: 'globalThis.asked = []; globalThis.answer = true; globalThis.confirm = (text) => { asked.push(text); return answer; };' });
    const { evaluate } = page;
    const toggle = () => evaluate("document.querySelector('srf-system-agent-terminal button').innerText");
    const until = async (is) => { for (let i = 0; i < 100; ++i) { if (await is().catch(() => false)) return; await sleep(100); } assert.fail('never: ' + is); };
    const press = (label) => evaluate(`[...document.querySelectorAll('srf-system-agent-terminal button')].find((button) => button.innerText === ${JSON.stringify(label)}).click()`);
    const star = (app) => evaluate(`star = '${app}'; srfViz.host.references.next(star); 0`);
    /** what went out: [method, App, typed], one line per press; the first lines of the questions */
    const went = async () => {
      await sleep(300);
      const [out, questions] = await evaluate('[sent.splice(0), asked.splice(0)]');
      return [out.flatMap(([method, app, typed]) => (typed ? typed.split('\r').filter(Boolean).map((line) => [method, app, line]) : [[method, app]])), questions.map((text) => text.split('\n')[0])];
    };
    await until(() => evaluate("Boolean(document.querySelector('srf-system-agent-terminal button'))"));
    await evaluate(`globalThis.star = '${A}'; globalThis.sent = []; globalThis.slow = 0;
      { const { host } = srfViz, { callService } = host;
        host.reference = () => star;
        host.publishString = (topic, text) => { sent.push([...topic.split('\\0'), JSON.parse(text).data]); return true; };
        host.callService = async (method, params, { app = star, ...options } = {}) => {
          if (!method.startsWith('system/')) return callService(method, params, { ...options, app });
          if (method !== 'system/terminal/resize') sent.push([method, app]);
          await new Promise((ok) => setTimeout(ok, slow));
          return { ok: method !== 'system/terminal/close', id: 1, app, output: '' };
        }; } 0`);

    // no shell yet, and the reference changes while the terminal is still being loaded: all of it goes to the App of the question
    await evaluate(`[...document.querySelectorAll('srf-system-agent-terminal button')].find((button) => button.innerText === '${text.restart}').click(); star = '${B}'; srfViz.host.references.next(star); 0`);
    await until(async () => (await toggle()) === text.closeA);
    assert.deepEqual(await went(), [[['system/terminal/open', A], ['system/command', A]], [text.on + 'robot_a#aaaaaa']]);
    for (const label of [text.reboot, text.off, text.restart]) await press(label);
    assert.deepEqual(await went(), [[['system/terminal/in', A, 'sudo reboot'], ['system/terminal/in', A, 'sudo shutdown -h now'], ['system/command', A]], Array(3).fill(text.on + 'robot_a#aaaaaa')]);
    // the keys go to the terminal then: Enter must not press the button again
    await evaluate("document.querySelector('srf-system-agent-terminal [data-preset]').focus(); 0");
    await press(text.reboot);
    await went();
    assert.ok(await evaluate("document.activeElement.matches('.res-term textarea')"), 'focus in the terminal');
    await evaluate('answer = false');
    for (const label of [text.reboot, text.off, text.restart]) await press(label);
    assert.deepEqual((await went())[0], [], 'answered no');
    await star(A);
    assert.equal(await toggle(), text.close);
    await star(B);

    // no shell: the reference. It is another one before the shell is open: still the App of the question
    await press(text.closeA);
    await until(async () => (await toggle()) === text.open);
    await went();
    await evaluate('answer = true; slow = 400; 0');
    await press(text.restart);
    await star(A);
    await press(text.reboot);
    await sleep(1000);
    const [sent, asked] = await went();
    assert.deepEqual(sent.map(([method, app]) => [method, app]).sort(), [['system/command', B], ['system/terminal/in', B], ['system/terminal/open', B]]);
    assert.deepEqual(asked, Array(2).fill(text.on + 'robot_b#bbbbbb'));
    assert.deepEqual(page.troubles, []);
    await page.close();
  }
} finally {
  await server.stop();
}
